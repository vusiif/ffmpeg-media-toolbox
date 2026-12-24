#include "FFmpegProcess.h"

#include <QCoreApplication>
#include <QRegularExpression>

FFmpegProcess::FFmpegProcess(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
    , m_killTimer(new QTimer(this))
{
    m_process->setProcessChannelMode(QProcess::SeparateChannels);

    connect(m_process, &QProcess::readyReadStandardOutput, this, &FFmpegProcess::onReadyReadStdout);
    connect(m_process, &QProcess::readyReadStandardError, this, &FFmpegProcess::onReadyReadStderr);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &FFmpegProcess::onFinished);
    connect(m_process, &QProcess::errorOccurred, this, &FFmpegProcess::onErrorOccurred);

    m_killTimer->setSingleShot(true);
    m_killTimer->setInterval(3000);
    connect(m_killTimer, &QTimer::timeout, this, [this]() {
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
        }
    });
}

FFmpegProcess::~FFmpegProcess()
{
    // Never emit from a half-destroyed object; the receiver (JobQueue) may
    // already have torn down its members.
    m_shuttingDown = true;
    if (m_killTimer) {
        m_killTimer->stop();
    }
    disconnect(m_process, nullptr, this, nullptr);
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

QStringList FFmpegProcess::progressArguments()
{
    return {
        QStringLiteral("-progress"),
        QStringLiteral("pipe:1"),
        QStringLiteral("-nostats"),
    };
}

QStringList FFmpegProcess::buildInvocationArguments(const QStringList &arguments)
{
    QStringList args = progressArguments();
    args.append(arguments);
    return args;
}

bool FFmpegProcess::start(const QString &program, const QStringList &arguments,
                          double totalDuration, bool useFFmpegProgress)
{
    if (m_shuttingDown) {
        return false;
    }
    if (m_process->state() != QProcess::NotRunning) {
        return false;
    }

    m_totalDuration = totalDuration;
    m_useFFmpegProgress = useFFmpegProgress;
    m_progress = 0;
    m_stderrBytes.clear();
    m_stderrLineBuffer.clear();
    m_stderrOutput.clear();
    m_progressBuffer.clear();
    m_currentProgress = FFmpegProgress();
    m_finishedEmitted = false;
    m_cancelRequested = false;

    setState(State::Running);
    m_process->start(program, m_useFFmpegProgress ? buildInvocationArguments(arguments) : arguments);

    if (!m_process->waitForStarted(2000)) {
        const QString errStr = m_process->errorString();
        if (m_stderrOutput.isEmpty() && !errStr.isEmpty()) {
            m_stderrOutput = errStr;
        }
        setState(State::Failed);
        emitFinishedOnce(false);
        return false;
    }

    return true;
}

void FFmpegProcess::cancel()
{
    if (m_shuttingDown || m_process->state() == QProcess::NotRunning) {
        return;
    }

    m_cancelRequested = true;
    setState(State::Cancelled);
    if (m_useFFmpegProgress) {
        m_process->write("q\n");
        m_process->closeWriteChannel();
    } else {
        m_process->closeWriteChannel();
        m_process->terminate();
    }
    m_killTimer->start();
}

void FFmpegProcess::kill()
{
    if (m_shuttingDown || m_process->state() == QProcess::NotRunning) {
        return;
    }

    m_cancelRequested = true;
    setState(State::Cancelled);
    m_process->kill();
}

bool FFmpegProcess::isRunning() const { return m_state == State::Running; }
double FFmpegProcess::progress() const { return m_progress; }
FFmpegProcess::State FFmpegProcess::state() const { return m_state; }
QString FFmpegProcess::lastError() const { return m_stderrOutput; }
QString FFmpegProcess::stderrOutput() const { return m_stderrOutput; }
int FFmpegProcess::exitCode() const { return m_process->exitCode(); }
FFmpegProgress FFmpegProcess::currentProgress() const { return m_currentProgress; }

void FFmpegProcess::processMonitorBuffer(QByteArray &buffer, bool flushRemainder)
{
    int splitIdx = -1;
    auto findNextDelimiter = [](const QByteArray &buf) -> int {
        const int nl = buf.indexOf('\n');
        const int cr = buf.indexOf('\r');
        if (nl < 0) return cr;
        if (cr < 0) return nl;
        return qMin(nl, cr);
    };

    while ((splitIdx = findNextDelimiter(buffer)) >= 0) {
        const QByteArray rawLine = buffer.left(splitIdx);
        buffer.remove(0, splitIdx + 1);

        const QString line = QString::fromUtf8(rawLine).trimmed();
        if (!line.isEmpty()) {
            double fraction = m_progress;
            if (parseMagickMonitorLine(line, fraction) && !qFuzzyCompare(m_progress, fraction)) {
                m_progress = fraction;
                emit progressChanged();
            }
            emit logMessage(line);
        }
    }

    if (flushRemainder && !buffer.isEmpty()) {
        const QString line = QString::fromUtf8(buffer).trimmed();
        buffer.clear();
        if (!line.isEmpty()) {
            double fraction = m_progress;
            if (parseMagickMonitorLine(line, fraction) && !qFuzzyCompare(m_progress, fraction)) {
                m_progress = fraction;
                emit progressChanged();
            }
            emit logMessage(line);
        }
    }

    if (buffer.size() > 65536) {
        buffer = buffer.right(32768);
    }
}

void FFmpegProcess::processStdoutBuffer(bool flushRemainder)
{
    if (!m_useFFmpegProgress) {
        processMonitorBuffer(m_progressBuffer, flushRemainder);
        return;
    }

    int newlineIdx;
    while ((newlineIdx = m_progressBuffer.indexOf('\n')) >= 0) {
        const QByteArray rawLine = m_progressBuffer.left(newlineIdx);
        m_progressBuffer.remove(0, newlineIdx + 1);

        const QString line = QString::fromUtf8(rawLine).trimmed();
        if (!line.isEmpty()) {
            double fraction = m_progress;
            if (parseProgressLine(line, m_currentProgress, m_totalDuration, fraction)) {
                m_progress = fraction;
                emit progressChanged();
            }
            emit logMessage(line);
        }
    }

    if (flushRemainder && !m_progressBuffer.isEmpty()) {
        const QString line = QString::fromUtf8(m_progressBuffer).trimmed();
        m_progressBuffer.clear();
        if (!line.isEmpty()) {
            double fraction = m_progress;
            if (parseProgressLine(line, m_currentProgress, m_totalDuration, fraction)) {
                m_progress = fraction;
                emit progressChanged();
            }
            emit logMessage(line);
        }
    }

    if (m_progressBuffer.size() > 65536) {
        m_progressBuffer = m_progressBuffer.right(32768);
    }
}

void FFmpegProcess::processStderrData(const QByteArray &data)
{
    if (data.isEmpty()) {
        return;
    }
    m_stderrBytes.append(data);
    // Retain the most recent ~64KB of stderr bytes to prevent unbounded memory growth
    // and avoid splitting multi-byte UTF-8 sequences during chunked reads.
    constexpr qsizetype kMaxStderrBytes = 65536;
    if (m_stderrBytes.size() > kMaxStderrBytes * 2) {
        qsizetype drop = m_stderrBytes.size() - kMaxStderrBytes;
        while (drop < m_stderrBytes.size() && (static_cast<unsigned char>(m_stderrBytes.at(drop)) & 0xC0) == 0x80) {
            ++drop;
        }
        m_stderrBytes.remove(0, drop);
    }
    m_stderrOutput = QString::fromUtf8(m_stderrBytes);
    if (!m_useFFmpegProgress) {
        m_stderrLineBuffer.append(data);
        processMonitorBuffer(m_stderrLineBuffer, false);
    }
}

void FFmpegProcess::onReadyReadStdout()
{
    m_progressBuffer.append(m_process->readAllStandardOutput());
    processStdoutBuffer(false);
}

void FFmpegProcess::onReadyReadStderr()
{
    processStderrData(m_process->readAllStandardError());
}

void FFmpegProcess::onFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    m_killTimer->stop();

    // Drain any buffered output emitted just before process exit.
    m_progressBuffer.append(m_process->readAllStandardOutput());
    processStdoutBuffer(true);
    processStderrData(m_process->readAllStandardError());
    if (!m_useFFmpegProgress) {
        processMonitorBuffer(m_stderrLineBuffer, true);
    }

    if (m_cancelRequested) {
        setState(State::Cancelled);
        emitFinishedOnce(false);
        return;
    }

    if (exitStatus == QProcess::CrashExit || exitCode != 0) {
        setState(State::Failed);
        emitFinishedOnce(false);
    } else {
        m_progress = 1.0;
        emit progressChanged();
        setState(State::Finished);
        emitFinishedOnce(true);
    }
}

void FFmpegProcess::onErrorOccurred(QProcess::ProcessError error)
{
    if (error == QProcess::FailedToStart) {
        const QString errStr = m_process->errorString();
        if (m_stderrOutput.isEmpty() && !errStr.isEmpty()) {
            m_stderrOutput = errStr;
        }
        setState(State::Failed);
        emitFinishedOnce(false);
    }
}

void FFmpegProcess::emitFinishedOnce(bool success)
{
    // QProcess can surface the same failure through both errorOccurred and
    // finished (and start() reports it too); downstream accounting must see
    // exactly one finished per run.
    if (m_finishedEmitted || m_shuttingDown) {
        return;
    }
    m_finishedEmitted = true;
    emit finished(success);
}

bool FFmpegProcess::parseProgressLine(const QString &line, FFmpegProgress &progress,
                                      double totalDuration, double &fraction)
{
    int eqIdx = line.indexOf(QLatin1Char('='));
    if (eqIdx < 0) {
        return false;
    }

    QString key = line.left(eqIdx).trimmed();
    QString value = line.mid(eqIdx + 1).trimmed();

    if (key == QStringLiteral("frame")) {
        progress.frame = value.toLongLong();
    } else if (key == QStringLiteral("fps")) {
        progress.fps = value.toDouble();
    } else if (key == QStringLiteral("out_time_us")) {
        if (value.compare(QLatin1String("N/A"), Qt::CaseInsensitive) == 0) {
            return false;
        }
        bool ok = false;
        const qint64 outTimeUs = value.toLongLong(&ok);
        if (!ok) {
            return false;
        }
        progress.outTimeUs = outTimeUs;

        if (totalDuration > 0) {
            double currentSec = progress.outTimeUs / 1000000.0;
            fraction = qBound(0.0, currentSec / totalDuration, 1.0);
            progress.percent = fraction * 100.0;
            return true;
        }
    } else if (key == QStringLiteral("speed")) {
        QString speedStr = value;
        if (speedStr.endsWith(QLatin1Char('x'))) {
            speedStr.chop(1);
        }
        progress.speed = speedStr.toDouble();
    } else if (key == QStringLiteral("progress")) {
        if (value == QStringLiteral("end")) {
            fraction = 1.0;
            return true;
        }
    }

    return false;
}

bool FFmpegProcess::parseMagickMonitorLine(const QString &line, double &fraction)
{
    static const QRegularExpression kMonitorRegex(
        QStringLiteral(R"((\d+)%\s+complete)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = kMonitorRegex.match(line);
    if (!match.hasMatch()) {
        return false;
    }

    bool ok = false;
    const int percent = match.captured(1).toInt(&ok);
    if (!ok) {
        return false;
    }

    fraction = qBound(0.0, percent / 100.0, 0.99);
    return true;
}

void FFmpegProcess::setState(State state)
{
    if (m_state == state) {
        return;
    }
    m_state = state;
    emit stateChanged();
}
