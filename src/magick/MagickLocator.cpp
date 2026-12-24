#include "MagickLocator.h"
#include "app/AppSettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QtConcurrent>

static constexpr auto kSettingsGroup = "magick";
static constexpr auto kKeyPath = "path";
static constexpr auto kKeyCustomPath = "customPath";

MagickLocator::MagickLocator(QObject *parent)
    : MagickLocator(QString(), parent)
{
}

MagickLocator::MagickLocator(const QString &settingsFilePath, QObject *parent)
    : QObject(parent)
    , m_settingsFilePath(settingsFilePath)
{
    loadSavedPaths();
    if (m_magickPath.isEmpty()) {
        autoDetectAsync();
    } else {
        m_detectionDone = true;
    }
}

MagickLocator::~MagickLocator()
{
    if (m_watcher) {
        disconnect(m_watcher, nullptr, this, nullptr);
        if (m_watcher->isRunning()) {
            m_watcher->cancel();
            m_watcher->waitForFinished();
        }
    }
}

QString MagickLocator::magickPath() const { return m_magickPath; }
QString MagickLocator::magickVersion() const { return m_magickVersion; }
bool MagickLocator::isValid() const { return !m_magickPath.isEmpty(); }

void MagickLocator::autoDetectAsync()
{
    const quint64 gen = ++m_detectGeneration;
    m_detectionDone = false;
    const QString appDir = QCoreApplication::instance()
        ? QCoreApplication::applicationDirPath()
        : QString();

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
            const bool found = !result.magick.path.isEmpty();
            if (found) {
                const bool changed = (m_magickPath != result.magick.path ||
                                      m_magickVersion != result.magick.version);
                m_magickPath = result.magick.path;
                m_magickVersion = result.magick.version;
                m_customPath = false;
                savePaths();
                if (changed) {
                    emit pathsChanged();
                }
            }
            emit detectionFinished(found);
        });
    }

    // Worker captures only value copies; never touches `this` or any QPointer.
    m_watcher->setFuture(QtConcurrent::run([gen, appDir]() -> DetectResult {
        return detect(gen, appDir);
    }));
}

bool MagickLocator::waitForDetection(int timeoutMs)
{
    if (isValid()) {
        return true;
    }
    if (m_detectionDone) {
        return false;
    }

    QEventLoop loop;
    connect(this, &MagickLocator::pathsChanged, &loop, &QEventLoop::quit);
    connect(this, &MagickLocator::detectionFinished, &loop, &QEventLoop::quit);

    QTimer timer;
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);

    loop.exec();
    return isValid();
}

bool MagickLocator::autoDetect()
{
    const quint64 gen = ++m_detectGeneration;
    const QString oldPath = m_magickPath;
    const QString oldVersion = m_magickVersion;

    m_magickPath.clear();
    m_magickVersion.clear();
    m_customPath = false;

    const QString appDir = QCoreApplication::instance()
        ? QCoreApplication::applicationDirPath()
        : QString();
    const DetectResult result = detect(gen, appDir);

    if (!result.magick.path.isEmpty()) {
        m_magickPath = result.magick.path;
        m_magickVersion = result.magick.version;
        savePaths();
    }

    m_detectionDone = true;

    if (m_magickPath != oldPath || m_magickVersion != oldVersion) {
        emit pathsChanged();
    }
    emit detectionFinished(isValid());

    return isValid();
}

void MagickLocator::setCustomPath(const QString &path)
{
    ++m_detectGeneration;
    m_detectionDone = true;

    const QString oldPath = m_magickPath;
    const QString oldVersion = m_magickVersion;

    const ProbeResult result = probe(path);
    if (!result.path.isEmpty()) {
        m_magickPath = result.path;
        m_magickVersion = result.version;
        m_customPath = true;
        savePaths();
    } else {
        m_magickPath.clear();
        m_magickVersion.clear();
        m_customPath = false;
    }

    if (m_magickPath != oldPath || m_magickVersion != oldVersion) {
        emit pathsChanged();
    }
}

void MagickLocator::resetToAutoDetect()
{
    m_customPath = false;
    m_magickPath.clear();
    m_magickVersion.clear();
    savePaths();
    autoDetect();
}

MagickLocator::DetectResult MagickLocator::detect(quint64 generation, const QString &appDir)
{
    DetectResult res;
    res.generation = generation;

    const QStringList candidates = candidatePaths(appDir);
    for (const QString &candidate : candidates) {
        const ProbeResult probed = probe(candidate);
        if (!probed.path.isEmpty()) {
            res.magick = probed;
            break;
        }
    }
    return res;
}

MagickLocator::ProbeResult MagickLocator::probe(const QString &candidate)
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

    const QString output = QString::fromUtf8(proc.readAllStandardOutput());
    QString version;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString trimmed = rawLine.trimmed();
        if (!trimmed.isEmpty()) {
            version = trimmed;
            break;
        }
    }

    if (version.isEmpty() || !version.contains(QLatin1String("ImageMagick"), Qt::CaseInsensitive)) {
        return {};
    }

    return {fi.absoluteFilePath(), version};
}

QStringList MagickLocator::candidatePaths(const QString &appDir)
{
    QStringList candidates;

    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("magick"));
    if (!inPath.isEmpty()) {
        candidates << inPath;
    }

#ifdef Q_OS_WIN
    const QString exeName = QStringLiteral("magick.exe");
    const QString userProfile = qEnvironmentVariable("USERPROFILE");
    if (!userProfile.isEmpty()) {
        candidates << QDir(userProfile).absoluteFilePath(QStringLiteral("scoop/apps/imagemagick/current/") + exeName);
        candidates << QDir(userProfile).absoluteFilePath(QStringLiteral("scoop/shims/") + exeName);
    }

    QString programFiles = qEnvironmentVariable("ProgramFiles");
    if (programFiles.isEmpty()) {
        programFiles = QStringLiteral("C:/Program Files");
    }
    QDir pfDir(programFiles);
    if (pfDir.exists()) {
        const QStringList imDirs = pfDir.entryList({QStringLiteral("ImageMagick-*")},
                                                   QDir::Dirs | QDir::NoDotAndDotDot,
                                                   QDir::Name | QDir::Reversed);
        for (const QString &dirName : imDirs) {
            candidates << pfDir.absoluteFilePath(dirName + QLatin1Char('/') + exeName);
        }
    }

    QString programData = qEnvironmentVariable("ProgramData");
    if (programData.isEmpty()) {
        programData = QStringLiteral("C:/ProgramData");
    }
    candidates << QDir(programData).absoluteFilePath(QStringLiteral("chocolatey/bin/") + exeName);

    if (!appDir.isEmpty()) {
        candidates << QDir(appDir).absoluteFilePath(exeName);
    }
#else
    const QString exeName = QStringLiteral("magick");
    if (!appDir.isEmpty()) {
        candidates << QDir(appDir).absoluteFilePath(exeName);
    }
    candidates << QStringLiteral("/usr/bin/") + exeName;
    candidates << QStringLiteral("/usr/local/bin/") + exeName;
    candidates << QStringLiteral("/opt/homebrew/bin/") + exeName;
    candidates << QDir::homePath() + QStringLiteral("/bin/") + exeName;
#endif

    candidates.removeDuplicates();
    return candidates;
}

std::unique_ptr<QSettings> MagickLocator::makeSettings() const
{
    if (!m_settingsFilePath.isEmpty()) {
        return std::make_unique<QSettings>(m_settingsFilePath, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(AppSettings::organization(), AppSettings::application());
}

void MagickLocator::loadSavedPaths()
{
    auto settings = makeSettings();
    settings->beginGroup(kSettingsGroup);

    m_customPath = settings->value(kKeyCustomPath, false).toBool();
    if (m_customPath) {
        const QString savedPath = settings->value(kKeyPath).toString();
        if (!savedPath.isEmpty()) {
            const ProbeResult result = probe(savedPath);
            if (!result.path.isEmpty()) {
                m_magickPath = result.path;
                m_magickVersion = result.version;
            }
        }
    }

    settings->endGroup();
}

void MagickLocator::savePaths() const
{
    auto settings = makeSettings();
    settings->beginGroup(kSettingsGroup);
    settings->setValue(kKeyCustomPath, m_customPath);
    settings->setValue(kKeyPath, m_magickPath);
    settings->endGroup();
    if (!m_settingsFilePath.isEmpty()) {
        settings->sync();
    }
}
