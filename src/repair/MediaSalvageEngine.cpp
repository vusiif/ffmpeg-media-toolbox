#include "MediaSalvageEngine.h"

#include "ffmpeg/FFmpegLocator.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QtMath>

MediaSalvageEngine::MediaSalvageEngine(const FFmpegLocator *locator, QObject *parent)
    : QObject(parent)
    , m_locator(locator)
    , m_process(new QProcess(this))
{
    connect(m_process, &QProcess::readyReadStandardOutput,
            this, &MediaSalvageEngine::onReadyReadStdout);
    connect(m_process, &QProcess::readyReadStandardError,
            this, &MediaSalvageEngine::onReadyReadStderr);
    connect(m_process, &QProcess::finished,
            this, &MediaSalvageEngine::onProcessFinished);
    connect(m_process, &QProcess::errorOccurred,
            this, &MediaSalvageEngine::onProcessError);
}

MediaSalvageEngine::~MediaSalvageEngine()
{
    if (m_process) {
        disconnect(m_process, nullptr, this, nullptr);
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
    }
}

bool MediaSalvageEngine::start(const QString &inputPath,
                               const QString &outputPath,
                               SalvageMode mode,
                               double totalDuration)
{
    if (m_process->state() != QProcess::NotRunning) {
        return false;
    }

    if (!m_locator || m_locator->ffmpegPath().isEmpty()) {
        m_lastError = QStringLiteral("FFmpeg executable not found.");
        setState(State::Failed);
        emit finished(false, QString(), m_lastError);
        return false;
    }

    const QFileInfo inInfo(inputPath);
    if (!inInfo.exists() || !inInfo.isFile()) {
        m_lastError = QStringLiteral("Input file does not exist: %1").arg(inputPath);
        setState(State::Failed);
        emit finished(false, QString(), m_lastError);
        return false;
    }

    const QFileInfo outInfo(outputPath);
    if (!QDir().mkpath(outInfo.absolutePath())) {
        m_lastError = QStringLiteral("Failed to create output directory: %1").arg(outInfo.absolutePath());
        setState(State::Failed);
        emit finished(false, QString(), m_lastError);
        return false;
    }

    m_outputExistedBefore = outInfo.exists();
    m_outputMtimeBeforeMs = m_outputExistedBefore ? outInfo.lastModified().toMSecsSinceEpoch() : 0;
    m_outputSizeBefore = m_outputExistedBefore ? outInfo.size() : 0;

    m_inputPath = inputPath;
    m_outputPath = outputPath;
    m_mode = mode;
    m_totalDuration = totalDuration;
    m_progress = 0.0;
    m_lastError.clear();
    m_stdoutBuffer.clear();
    m_stderrBuffer.clear();

    const QStringList args = buildArguments(inputPath, outputPath, mode);

    setState(State::Running);
    emit progressChanged(0.0);
    emit statusMessage(mode == SalvageMode::FastRemux
                           ? QStringLiteral("Starting fast lossless salvage...")
                           : QStringLiteral("Starting force transcode salvage..."));

    m_process->start(m_locator->ffmpegPath(), args);
    if (!m_process->waitForStarted(5000)) {
        m_lastError = QStringLiteral("Failed to start FFmpeg process.");
        setState(State::Failed);
        emit finished(false, QString(), m_lastError);
        return false;
    }

    return true;
}

void MediaSalvageEngine::cancel()
{
    if (m_process->state() == QProcess::NotRunning) {
        return;
    }

    setState(State::Cancelled);
    emit statusMessage(QStringLiteral("Salvage operation cancelled by user."));
    m_process->kill();
}

bool MediaSalvageEngine::isRunning() const
{
    return m_state == State::Running;
}

MediaSalvageEngine::State MediaSalvageEngine::state() const
{
    return m_state;
}

MediaSalvageEngine::SalvageMode MediaSalvageEngine::mode() const
{
    return m_mode;
}

QString MediaSalvageEngine::inputPath() const
{
    return m_inputPath;
}

QString MediaSalvageEngine::outputPath() const
{
    return m_outputPath;
}

QString MediaSalvageEngine::lastError() const
{
    return m_lastError;
}

double MediaSalvageEngine::progress() const
{
    return m_progress;
}

QStringList MediaSalvageEngine::buildArguments(const QString &inputPath,
                                              const QString &outputPath,
                                              SalvageMode mode)
{
    QStringList args;
    args << QStringLiteral("-nostats")
         << QStringLiteral("-progress") << QStringLiteral("pipe:1")
         << QStringLiteral("-y")
         << QStringLiteral("-err_detect") << QStringLiteral("ignore_err")
         << QStringLiteral("-fflags") << QStringLiteral("+genpts+discardcorrupt")
         << QStringLiteral("-i") << inputPath
         << QStringLiteral("-map") << QStringLiteral("0:v?")
         << QStringLiteral("-map") << QStringLiteral("0:a?");

    const QString suffix = QFileInfo(outputPath).suffix().toLower();
    const bool supportsFastStart = (suffix == QLatin1String("mp4") ||
                                    suffix == QLatin1String("mov") ||
                                    suffix == QLatin1String("m4v"));

    if (mode == SalvageMode::FastRemux) {
        args << QStringLiteral("-c") << QStringLiteral("copy");
        if (supportsFastStart) {
            args << QStringLiteral("-movflags") << QStringLiteral("+faststart");
        }
        args << outputPath;
    } else {
        args << QStringLiteral("-vf") << QStringLiteral("scale=trunc(iw/2)*2:trunc(ih/2)*2")
             << QStringLiteral("-c:v") << QStringLiteral("libx264")
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p")
             << QStringLiteral("-preset") << QStringLiteral("fast")
             << QStringLiteral("-crf") << QStringLiteral("23")
             << QStringLiteral("-c:a") << QStringLiteral("aac")
             << QStringLiteral("-b:a") << QStringLiteral("192k");
        if (supportsFastStart) {
            args << QStringLiteral("-movflags") << QStringLiteral("+faststart");
        }
        args << outputPath;
    }

    return args;
}

QString MediaSalvageEngine::suggestOutputPath(const QString &inputPath, SalvageMode mode)
{
    if (inputPath.isEmpty()) return QString();
    const QFileInfo fi(inputPath);
    const QString dir = fi.absolutePath();
    const QString base = fi.completeBaseName();
    const QString suffix = (mode == SalvageMode::ForceTranscode) ? QStringLiteral("mp4") : fi.suffix();
    const QString tag = (mode == SalvageMode::ForceTranscode)
                            ? QStringLiteral("_salvaged.")
                            : QStringLiteral("_repaired.");
    return dir + QStringLiteral("/") + base + tag + suffix;
}

void MediaSalvageEngine::setState(State newState)
{
    if (m_state != newState) {
        m_state = newState;
        emit stateChanged(newState);
    }
}

void MediaSalvageEngine::processStderrLine(const QString &line)
{
    emit logMessage(line);
    if (line.contains(QStringLiteral("error"), Qt::CaseInsensitive)
        || line.contains(QStringLiteral("invalid"), Qt::CaseInsensitive)
        || line.contains(QStringLiteral("fatal"), Qt::CaseInsensitive)) {
        m_lastError = line;
    }
}

void MediaSalvageEngine::flushBuffers()
{
    const QString outTail = QString::fromUtf8(m_stdoutBuffer).trimmed();
    m_stdoutBuffer.clear();
    if (!outTail.isEmpty()) {
        parseProgressLine(outTail);
    }

    const QString errTail = QString::fromUtf8(m_stderrBuffer).trimmed();
    m_stderrBuffer.clear();
    if (!errTail.isEmpty()) {
        processStderrLine(errTail);
    }
}

void MediaSalvageEngine::onReadyReadStdout()
{
    m_stdoutBuffer.append(m_process->readAllStandardOutput());
    int newlineIdx = -1;
    while ((newlineIdx = m_stdoutBuffer.indexOf('\n')) != -1) {
        const QString line = QString::fromUtf8(m_stdoutBuffer.left(newlineIdx)).trimmed();
        m_stdoutBuffer.remove(0, newlineIdx + 1);
        if (!line.isEmpty()) {
            parseProgressLine(line);
        }
    }
}

void MediaSalvageEngine::onReadyReadStderr()
{
    m_stderrBuffer.append(m_process->readAllStandardError());
    int newlineIdx = -1;
    while ((newlineIdx = m_stderrBuffer.indexOf('\n')) != -1) {
        const QString line = QString::fromUtf8(m_stderrBuffer.left(newlineIdx)).trimmed();
        m_stderrBuffer.remove(0, newlineIdx + 1);
        if (!line.isEmpty()) {
            processStderrLine(line);
        }
    }
}

void MediaSalvageEngine::parseProgressLine(const QString &line)
{
    if (line.startsWith(QStringLiteral("out_time_us="))) {
        const QString value = line.mid(12).trimmed();
        if (value == QLatin1String("N/A")) {
            return;
        }
        bool ok = false;
        const qint64 us = value.toLongLong(&ok);
        if (!ok || us < 0) {
            return;
        }
        const double sec = static_cast<double>(us) / 1000000.0;
        if (m_totalDuration > 0.0) {
            m_progress = qBound(0.0, sec / m_totalDuration, 0.99);
            emit progressChanged(m_progress);
        }
    } else if (line.startsWith(QStringLiteral("progress=end"))) {
        m_progress = 1.0;
        emit progressChanged(1.0);
    }
}

void MediaSalvageEngine::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    // Drain any unread data and flush trailing lines without newline
    onReadyReadStdout();
    onReadyReadStderr();
    flushBuffers();

    if (m_state == State::Cancelled) {
        emit finished(false, m_outputPath, QStringLiteral("Operation cancelled."));
        return;
    }

    const QFileInfo outInfo(m_outputPath);
    const bool outOk = outInfo.exists() && outInfo.isFile() && outInfo.size() > 0;
    const bool isFresh = outOk && (!m_outputExistedBefore
                                   || outInfo.lastModified().toMSecsSinceEpoch() > m_outputMtimeBeforeMs
                                   || outInfo.size() != m_outputSizeBefore);

    if (exitStatus == QProcess::NormalExit && exitCode == 0 && outOk) {
        m_progress = 1.0;
        emit progressChanged(1.0);
        setState(State::Success);
        emit statusMessage(QStringLiteral("Salvage finished successfully."));
        emit finished(true, m_outputPath, QString());
    } else if (exitStatus == QProcess::NormalExit && isFresh) {
        // In salvage scenarios, FFmpeg might return non-zero due to end-of-file truncation or dropped bad packets,
        // but still generate a new/updated non-empty output file during this run.
        m_progress = 1.0;
        emit progressChanged(1.0);
        setState(State::Success);
        emit statusMessage(QStringLiteral("Salvage completed with warnings (playable file generated)."));
        emit finished(true, m_outputPath, QString());
    } else {
        setState(State::Failed);
        if (m_lastError.isEmpty()) {
            m_lastError = QStringLiteral("FFmpeg exited with code %1 without generating valid output.").arg(exitCode);
        }
        emit statusMessage(QStringLiteral("Salvage failed: %1").arg(m_lastError));
        emit finished(false, m_outputPath, m_lastError);
    }
}

void MediaSalvageEngine::onProcessError(QProcess::ProcessError error)
{
    if (m_state == State::Cancelled) return;
    if (error == QProcess::FailedToStart) {
        m_lastError = QStringLiteral("FFmpeg process failed to start.");
        setState(State::Failed);
        emit finished(false, m_outputPath, m_lastError);
    }
}
