#include "FFmpegLocator.h"
#include "app/AppSettings.h"

#include <QProcess>
#include <QStandardPaths>
#include <QFileInfo>
#include <QDir>
#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>
#include <QtConcurrent>

static constexpr auto kSettingsGroup = "FFmpegLocator";
static constexpr auto kKeyFfmpeg = "ffmpegPath";
static constexpr auto kKeyFfprobe = "ffprobePath";
static constexpr auto kKeyCustom = "customPaths";

FFmpegLocator::FFmpegLocator(QObject *parent)
    : QObject(parent)
{
    loadSavedPaths();
    if (m_ffmpegPath.isEmpty() || m_ffprobePath.isEmpty()) {
        autoDetectAsync();
    } else {
        m_detectionDone = true;
    }
}

FFmpegLocator::~FFmpegLocator()
{
    if (m_watcher) {
        disconnect(m_watcher, nullptr, this, nullptr);
        if (m_watcher->isRunning()) {
            m_watcher->cancel();
            m_watcher->waitForFinished();
        }
    }
}

QString FFmpegLocator::ffmpegPath() const { return m_ffmpegPath; }
QString FFmpegLocator::ffprobePath() const { return m_ffprobePath; }
QString FFmpegLocator::ffmpegVersion() const { return m_ffmpegVersion; }
bool FFmpegLocator::isValid() const { return !m_ffmpegPath.isEmpty() && !m_ffprobePath.isEmpty(); }

void FFmpegLocator::autoDetectAsync()
{
    const quint64 gen = ++m_detectGeneration;
    m_detectionDone = false;
    const QString appDir = QCoreApplication::instance() ? QCoreApplication::applicationDirPath() : QString();

    if (!m_watcher) {
        m_watcher = new QFutureWatcher<DetectResult>(this);
        connect(m_watcher, &QFutureWatcher<DetectResult>::finished, this, [this]() {
            if (!m_watcher) {
                return;
            }
            const DetectResult result = m_watcher->result();
            if (result.generation != m_detectGeneration) {
                return;
            }
            m_detectionDone = true;
            const bool found = !result.ffmpeg.path.isEmpty() && !result.ffprobe.path.isEmpty();
            if (found) {
                m_ffmpegPath = result.ffmpeg.path;
                m_ffprobePath = result.ffprobe.path;
                m_ffmpegVersion = result.ffmpeg.version;
                m_customPaths = false;
                savePaths();
                emit pathsChanged();
            }
            emit detectionFinished(found);
        });
    }

    // Worker captures only value copies; never touches `this` or any QPointer.
    m_watcher->setFuture(QtConcurrent::run([gen, appDir]() -> DetectResult {
        DetectResult res;
        res.generation = gen;
        res.ffmpeg = probe(findInPath(QStringLiteral("ffmpeg")));
        if (res.ffmpeg.path.isEmpty()) {
            res.ffmpeg = probe(findCommonLocations(QStringLiteral("ffmpeg"), appDir));
        }

        res.ffprobe = probe(findInPath(QStringLiteral("ffprobe")));
        if (res.ffprobe.path.isEmpty()) {
            res.ffprobe = probe(findCommonLocations(QStringLiteral("ffprobe"), appDir));
        }
        return res;
    }));
}

bool FFmpegLocator::waitForDetection(int timeoutMs)
{
    if (isValid()) {
        return true;
    }
    if (m_detectionDone) {
        return false;
    }

    QEventLoop loop;
    connect(this, &FFmpegLocator::pathsChanged, &loop, &QEventLoop::quit);
    connect(this, &FFmpegLocator::detectionFinished, &loop, &QEventLoop::quit);

    QTimer timer;
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);

    loop.exec();
    return isValid();
}

bool FFmpegLocator::autoDetect()
{
    ++m_detectGeneration;
    QString oldFfmpeg = m_ffmpegPath;
    QString oldFfprobe = m_ffprobePath;
    QString oldVersion = m_ffmpegVersion;

    m_ffmpegPath.clear();
    m_ffprobePath.clear();
    m_ffmpegVersion.clear();
    m_customPaths = false;

    const QString appDir = QCoreApplication::instance() ? QCoreApplication::applicationDirPath() : QString();
    auto ffmpegResult = probe(findInPath(QStringLiteral("ffmpeg")));
    if (ffmpegResult.path.isEmpty()) {
        ffmpegResult = probe(findCommonLocations(QStringLiteral("ffmpeg"), appDir));
    }

    auto ffprobeResult = probe(findInPath(QStringLiteral("ffprobe")));
    if (ffprobeResult.path.isEmpty()) {
        ffprobeResult = probe(findCommonLocations(QStringLiteral("ffprobe"), appDir));
    }

    if (!ffmpegResult.path.isEmpty() && !ffprobeResult.path.isEmpty()) {
        m_ffmpegPath = ffmpegResult.path;
        m_ffprobePath = ffprobeResult.path;
        m_ffmpegVersion = ffmpegResult.version;
        savePaths();
    }

    m_detectionDone = true;

    if (m_ffmpegPath != oldFfmpeg || m_ffprobePath != oldFfprobe || m_ffmpegVersion != oldVersion) {
        emit pathsChanged();
    }
    emit detectionFinished(isValid());

    return isValid();
}

bool FFmpegLocator::setCustomPaths(const QString &ffmpeg, const QString &ffprobe)
{
    auto ffmpegResult = probe(ffmpeg);
    auto ffprobeResult = probe(ffprobe);

    if (ffmpegResult.path.isEmpty() || ffprobeResult.path.isEmpty()) {
        return false;
    }

    ++m_detectGeneration;
    m_detectionDone = true;
    m_ffmpegPath = ffmpegResult.path;
    m_ffprobePath = ffprobeResult.path;
    m_ffmpegVersion = ffmpegResult.version;
    m_customPaths = true;
    savePaths();
    emit pathsChanged();
    return true;
}

void FFmpegLocator::resetToAutoDetect()
{
    m_customPaths = false;
    m_ffmpegPath.clear();
    m_ffprobePath.clear();
    m_ffmpegVersion.clear();
    savePaths();
    autoDetect();
}

FFmpegLocator::ProbeResult FFmpegLocator::probe(const QString &candidate)
{
    if (candidate.isEmpty()) {
        return {};
    }

    QFileInfo fi(candidate);
    if (!fi.exists() || !fi.isExecutable()) {
        return {};
    }

    QProcess proc;
    proc.start(candidate, {QStringLiteral("-version")});
    if (!proc.waitForFinished(5000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return {};
    }

    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return {};
    }

    QString output = QString::fromUtf8(proc.readAllStandardOutput());
    QString version;
    auto lines = output.split(QLatin1Char('\n'));
    if (!lines.isEmpty()) {
        version = lines.first().trimmed();
    }

    return {fi.absoluteFilePath(), version};
}

QString FFmpegLocator::findInPath(const QString &executable)
{
    return QStandardPaths::findExecutable(executable);
}

QString FFmpegLocator::findCommonLocations(const QString &executable, const QString &appDir)
{
    QString exeName = executable;
#ifdef Q_OS_WIN
    exeName += QStringLiteral(".exe");
#endif

    QStringList candidates;

    if (!appDir.isEmpty()) {
        candidates << QDir(appDir).absoluteFilePath(exeName);
        candidates << QDir(appDir).absoluteFilePath(QStringLiteral("ffmpeg/") + exeName);
        candidates << QDir(appDir).absoluteFilePath(QStringLiteral("tools/") + exeName);
    }

#ifdef Q_OS_WIN
    QStringList envPaths = qEnvironmentVariable("PATH").split(QLatin1Char(';'));
    for (const QString &path : envPaths) {
        QString trimmed = path.trimmed();
        if (!trimmed.isEmpty()) {
            candidates << QDir(trimmed).absoluteFilePath(exeName);
        }
    }

    QString programFiles = qEnvironmentVariable("ProgramFiles");
    if (!programFiles.isEmpty()) {
        candidates << QDir(programFiles).absoluteFilePath(QStringLiteral("ffmpeg/bin/") + exeName);
        candidates << QDir(programFiles).absoluteFilePath(QStringLiteral("ffmpeg/") + exeName);
    }

    QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    if (!localAppData.isEmpty()) {
        candidates << QDir(localAppData).absoluteFilePath(QStringLiteral("ffmpeg/") + exeName);
        candidates << QDir(localAppData).absoluteFilePath(QStringLiteral("Microsoft/WinGet/Packages/ffmpeg/") + exeName);
    }

    QString scoop = qEnvironmentVariable("USERPROFILE");
    if (!scoop.isEmpty()) {
        candidates << QDir(scoop).absoluteFilePath(QStringLiteral("scoop/shims/") + exeName);
        candidates << QDir(scoop).absoluteFilePath(QStringLiteral("scoop/apps/ffmpeg/current/bin/") + exeName);
    }
#else
    candidates << QStringLiteral("/usr/bin/") + exeName;
    candidates << QStringLiteral("/usr/local/bin/") + exeName;
    candidates << QDir::homePath() + QStringLiteral("/bin/") + exeName;

    QString homebrew = QStringLiteral("/opt/homebrew/bin/") + exeName;
    candidates << homebrew;
#endif

    for (const QString &candidate : std::as_const(candidates)) {
        QFileInfo fi(candidate);
        if (fi.exists() && fi.isExecutable()) {
            return fi.absoluteFilePath();
        }
    }

    return {};
}

void FFmpegLocator::loadSavedPaths()
{
    QSettings settings(AppSettings::organization(), AppSettings::application());
    settings.beginGroup(kSettingsGroup);

    m_customPaths = settings.value(kKeyCustom, false).toBool();

    if (m_customPaths) {
        QString ffmpeg = settings.value(kKeyFfmpeg).toString();
        QString ffprobe = settings.value(kKeyFfprobe).toString();
        if (!ffmpeg.isEmpty() && !ffprobe.isEmpty()) {
            auto ffmpegResult = probe(ffmpeg);
            auto ffprobeResult = probe(ffprobe);
            if (!ffmpegResult.path.isEmpty() && !ffprobeResult.path.isEmpty()) {
                m_ffmpegPath = ffmpegResult.path;
                m_ffprobePath = ffprobeResult.path;
                m_ffmpegVersion = ffmpegResult.version;
            }
        }
    }

    settings.endGroup();
}

void FFmpegLocator::savePaths() const
{
    QSettings settings(AppSettings::organization(), AppSettings::application());
    settings.beginGroup(kSettingsGroup);
    settings.setValue(kKeyCustom, m_customPaths);
    settings.setValue(kKeyFfmpeg, m_ffmpegPath);
    settings.setValue(kKeyFfprobe, m_ffprobePath);
    settings.endGroup();
}
