#include "UntruncProcess.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

UntruncProcess::UntruncProcess(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
{
    connect(m_process, &QProcess::readyReadStandardOutput,
            this, &UntruncProcess::onReadyReadStdout);
    connect(m_process, &QProcess::readyReadStandardError,
            this, &UntruncProcess::onReadyReadStderr);
    connect(m_process, &QProcess::finished,
            this, &UntruncProcess::onFinished);
    connect(m_process, &QProcess::errorOccurred,
            this, &UntruncProcess::onErrorOccurred);
}

UntruncProcess::~UntruncProcess()
{
    if (m_process) {
        disconnect(m_process, nullptr, this, nullptr);
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
    }
}

bool UntruncProcess::start(const QString &program, const QString &referenceFile, const QString &corruptedFile)
{
    if (m_process->state() != QProcess::NotRunning) {
        return false;
    }

    m_referenceFile = referenceFile;
    m_corruptedFile = corruptedFile;
    m_fixedFilePath.clear();
    m_lastError.clear();
    m_stdoutBuffer.clear();
    m_stderrBuffer.clear();
    m_preRunSnapshot.clear();

    const QFileInfo progInfo(program);
    if (program.isEmpty() || !progInfo.exists() || !progInfo.isFile()) {
        m_lastError = QStringLiteral("Untrunc executable not found");
        setState(State::Failed);
        emit logMessage(m_lastError);
        emit finished(false, QString());
        return false;
    }

    const QFileInfo refInfo(referenceFile);
    if (referenceFile.isEmpty() || !refInfo.exists() || !refInfo.isFile()) {
        m_lastError = QStringLiteral("Reference file does not exist: %1").arg(referenceFile);
        setState(State::Failed);
        emit logMessage(m_lastError);
        emit finished(false, QString());
        return false;
    }

    const QFileInfo corruptInfo(corruptedFile);
    if (corruptedFile.isEmpty() || !corruptInfo.exists() || !corruptInfo.isFile()) {
        m_lastError = QStringLiteral("Corrupted file does not exist: %1").arg(corruptedFile);
        setState(State::Failed);
        emit logMessage(m_lastError);
        emit finished(false, QString());
        return false;
    }

    m_process->setWorkingDirectory(corruptInfo.absolutePath());
    snapshotDirectory(corruptInfo.absolutePath());

    const QStringList args = {
        QStringLiteral("-s"),
        QDir::toNativeSeparators(referenceFile),
        QDir::toNativeSeparators(corruptedFile)
    };

    setState(State::Running);
    m_process->start(program, args);

    if (!m_process->waitForStarted(5000)) {
        setState(State::Failed);
        emit finished(false, QString());
        return false;
    }

    return true;
}

void UntruncProcess::cancel()
{
    if (m_process->state() == QProcess::NotRunning) {
        return;
    }

    setState(State::Cancelled);
    m_process->kill();
}

bool UntruncProcess::isRunning() const
{
    return m_state == State::Running;
}

UntruncProcess::State UntruncProcess::state() const
{
    return m_state;
}

QString UntruncProcess::fixedFilePath() const
{
    return m_fixedFilePath;
}

QString UntruncProcess::lastError() const
{
    return m_lastError;
}

QString UntruncProcess::predictFixedPath(const QString &referenceFile, const QString &corruptedFile)
{
    const QFileInfo refInfo(referenceFile);
    QString refExt = refInfo.suffix().toLower();
    if (refExt.isEmpty()) refExt = QStringLiteral("mp4");

    // Primary: untrunc native convention `corrupted + "_fixed." + ext`
    const QString p1 = corruptedFile + QStringLiteral("_fixed.") + refExt;
    if (QFileInfo::exists(p1)) return p1;

    // Secondary: `baseName + "_fixed." + ext`
    const QFileInfo corruptInfo(corruptedFile);
    const QString p2 = corruptInfo.absolutePath() + QStringLiteral("/")
                       + corruptInfo.completeBaseName() + QStringLiteral("_fixed.") + refExt;
    if (QFileInfo::exists(p2)) return p2;

    // Check directory for fixed files matching exact stem prefix without wildcard metacharacters
    const QDir dir(corruptInfo.absolutePath());
    const QString stem = corruptInfo.completeBaseName();
    const QFileInfoList entries = dir.entryInfoList(QDir::Files, QDir::Time);
    for (const QFileInfo &entry : entries) {
        const QString name = entry.fileName();
        if (name.startsWith(stem, Qt::CaseInsensitive) &&
            name.contains(QLatin1String("_fixed"), Qt::CaseInsensitive)) {
            return entry.absoluteFilePath();
        }
    }

    return p1;
}

void UntruncProcess::snapshotDirectory(const QString &dirPath)
{
    m_preRunSnapshot.clear();
    const QDir dir(dirPath);
    const QFileInfoList entries = dir.entryInfoList(QDir::Files);
    for (const QFileInfo &entry : entries) {
        m_preRunSnapshot.insert(entry.fileName(),
                                qMakePair(entry.size(), entry.lastModified().toMSecsSinceEpoch()));
    }
}

bool UntruncProcess::isFreshFile(const QString &filePath) const
{
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile() || info.size() <= 0) {
        return false;
    }
    const auto it = m_preRunSnapshot.constFind(info.fileName());
    if (it == m_preRunSnapshot.constEnd()) {
        return true;
    }
    return (info.lastModified().toMSecsSinceEpoch() > it->second) || (info.size() != it->first);
}

QString UntruncProcess::findOutputFileAfterRun() const
{
    const QFileInfo refInfo(m_referenceFile);
    QString refExt = refInfo.suffix().toLower();
    if (refExt.isEmpty()) refExt = QStringLiteral("mp4");

    const QString p1 = m_corruptedFile + QStringLiteral("_fixed.") + refExt;
    if (isFreshFile(p1)) return p1;

    const QFileInfo corruptInfo(m_corruptedFile);
    const QString p2 = corruptInfo.absolutePath() + QStringLiteral("/")
                       + corruptInfo.completeBaseName() + QStringLiteral("_fixed.") + refExt;
    if (isFreshFile(p2)) return p2;

    const QDir dir(corruptInfo.absolutePath());
    const QString stem = corruptInfo.completeBaseName();
    const QFileInfoList entries = dir.entryInfoList(QDir::Files, QDir::Time);
    for (const QFileInfo &entry : entries) {
        const QString name = entry.fileName();
        if (name.startsWith(stem, Qt::CaseInsensitive) &&
            name.contains(QLatin1String("_fixed"), Qt::CaseInsensitive) &&
            isFreshFile(entry.absoluteFilePath())) {
            return entry.absoluteFilePath();
        }
    }

    return QString();
}

void UntruncProcess::appendLastError(const QString &text)
{
    if (text.isEmpty()) return;
    m_lastError.append(text);
    if (m_lastError.size() > kMaxLastErrorChars) {
        m_lastError = m_lastError.right(kMaxLastErrorChars);
    }
}

void UntruncProcess::setState(State state)
{
    if (m_state != state) {
        m_state = state;
        emit stateChanged(m_state);
    }
}

void UntruncProcess::processOutputBuffer(QString &buffer)
{
    static const QRegularExpression delimiterRegex(QStringLiteral("[\r\n]"));
    static const QRegularExpression pctRegex(QStringLiteral(R"((\d+(?:\.\d+)?)\s*%)"));

    int idx;
    while ((idx = buffer.indexOf(delimiterRegex)) >= 0) {
        QString line = buffer.left(idx).trimmed();
        int skip = 1;
        if (idx + 1 < buffer.size()) {
            const QChar c1 = buffer.at(idx);
            const QChar c2 = buffer.at(idx + 1);
            if ((c1 == QLatin1Char('\r') && c2 == QLatin1Char('\n')) ||
                (c1 == QLatin1Char('\n') && c2 == QLatin1Char('\r'))) {
                skip = 2;
            }
        }
        buffer = buffer.mid(idx + skip);

        if (!line.isEmpty()) {
            const auto match = pctRegex.match(line);
            if (match.hasMatch()) {
                const double pct = match.captured(1).toDouble();
                emit progressChanged(qBound(0.0, pct / 100.0, 1.0));
            }
            emit logMessage(line);
        }
    }
}

void UntruncProcess::processRawBuffer(QByteArray &buffer, bool isStderr)
{
    static const QRegularExpression pctRegex(QStringLiteral(R"((\d+(?:\.\d+)?)\s*%)"));

    int idx = -1;
    while (true) {
        const int rIdx = buffer.indexOf('\r');
        const int nIdx = buffer.indexOf('\n');
        if (rIdx < 0 && nIdx < 0) break;
        if (rIdx >= 0 && nIdx >= 0) {
            idx = qMin(rIdx, nIdx);
        } else {
            idx = qMax(rIdx, nIdx);
        }

        int skip = 1;
        if (idx + 1 < buffer.size()) {
            const char c1 = buffer.at(idx);
            const char c2 = buffer.at(idx + 1);
            if ((c1 == '\r' && c2 == '\n') || (c1 == '\n' && c2 == '\r')) {
                skip = 2;
            }
        }

        const QString line = QString::fromUtf8(buffer.left(idx)).trimmed();
        buffer.remove(0, idx + skip);

        if (!line.isEmpty()) {
            if (isStderr) {
                appendLastError(line + QLatin1Char('\n'));
            }
            const auto match = pctRegex.match(line);
            if (match.hasMatch()) {
                const double pct = match.captured(1).toDouble();
                emit progressChanged(qBound(0.0, pct / 100.0, 1.0));
            }
            emit logMessage(line);
        }
    }
}

void UntruncProcess::onReadyReadStdout()
{
    m_stdoutBuffer.append(m_process->readAllStandardOutput());
    processRawBuffer(m_stdoutBuffer, false);
}

void UntruncProcess::onReadyReadStderr()
{
    m_stderrBuffer.append(m_process->readAllStandardError());
    processRawBuffer(m_stderrBuffer, true);
}

void UntruncProcess::onFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    // Drain any unread data and flush trailing partial lines
    onReadyReadStdout();
    onReadyReadStderr();

    if (!m_stdoutBuffer.isEmpty()) {
        const QString tail = QString::fromUtf8(m_stdoutBuffer).trimmed();
        m_stdoutBuffer.clear();
        if (!tail.isEmpty()) {
            emit logMessage(tail);
        }
    }
    if (!m_stderrBuffer.isEmpty()) {
        const QString tail = QString::fromUtf8(m_stderrBuffer).trimmed();
        m_stderrBuffer.clear();
        if (!tail.isEmpty()) {
            appendLastError(tail);
            emit logMessage(tail);
        }
    }

    if (m_state == State::Cancelled) {
        m_preRunSnapshot.clear();
        emit finished(false, QString());
        return;
    }

    const QString freshFixed = findOutputFileAfterRun();
    m_preRunSnapshot.clear();

    const bool hasFreshOutput = !freshFixed.isEmpty();
    // Only treat non-zero exit as success if a newly created/updated non-empty file was produced during this run.
    const bool success = (exitStatus == QProcess::NormalExit) && hasFreshOutput &&
                         (exitCode == 0 || QFileInfo(freshFixed).size() > 0);

    if (success) {
        emit progressChanged(1.0);
        m_fixedFilePath = freshFixed;
        setState(State::Finished);
        emit finished(true, m_fixedFilePath);
    } else {
        setState(State::Failed);
        emit finished(false, QString());
    }
}

void UntruncProcess::onErrorOccurred(QProcess::ProcessError error)
{
    if (m_state == State::Cancelled) return;
    if (error == QProcess::FailedToStart) {
        m_preRunSnapshot.clear();
        m_lastError = QStringLiteral("Failed to start untrunc process");
        setState(State::Failed);
        emit finished(false, QString());
    }
}
