#pragma once

#include <QHash>
#include <QObject>
#include <QPair>
#include <QProcess>
#include <QString>

class UntruncProcess : public QObject
{
    Q_OBJECT

public:
    enum class State {
        Idle,
        Running,
        Finished,
        Failed,
        Cancelled
    };
    Q_ENUM(State)

    explicit UntruncProcess(QObject *parent = nullptr);
    ~UntruncProcess() override;

    bool start(const QString &program, const QString &referenceFile, const QString &corruptedFile);
    void cancel();

    bool isRunning() const;
    State state() const;
    QString fixedFilePath() const;
    QString lastError() const;

    static QString predictFixedPath(const QString &referenceFile, const QString &corruptedFile);

signals:
    void stateChanged(UntruncProcess::State state);
    void logMessage(const QString &line);
    void progressChanged(double fraction);
    void finished(bool success, const QString &fixedFilePath);

private slots:
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onErrorOccurred(QProcess::ProcessError error);

private:
    void setState(State state);
    void processOutputBuffer(QString &buffer);
    void processRawBuffer(QByteArray &buffer, bool isStderr);
    void appendLastError(const QString &text);
    void snapshotDirectory(const QString &dirPath);
    bool isFreshFile(const QString &filePath) const;
    QString findOutputFileAfterRun() const;

    static constexpr int kMaxLastErrorChars = 65536;

    QProcess *m_process = nullptr;
    State m_state = State::Idle;
    QString m_referenceFile;
    QString m_corruptedFile;
    QString m_fixedFilePath;
    QByteArray m_stdoutBuffer;
    QByteArray m_stderrBuffer;
    QString m_lastError;
    QHash<QString, QPair<qint64, qint64>> m_preRunSnapshot;

    friend class tst_UntruncProcess;
};
