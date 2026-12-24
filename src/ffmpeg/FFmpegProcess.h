#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>

struct FFmpegProgress {
    qint64 frame = 0;
    qint64 outTimeUs = 0;
    double fps = 0;
    double speed = 0;
    qint64 totalSize = 0;
    double percent = 0;
};

class FFmpegProcess : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY finished)

public:
    enum class State {
        Idle,
        Running,
        Finished,
        Failed,
        Cancelled
    };
    Q_ENUM(State)

    explicit FFmpegProcess(QObject *parent = nullptr);
    ~FFmpegProcess() override;

    bool start(const QString &program, const QStringList &arguments, double totalDuration = 0,
               bool useFFmpegProgress = true);
    void cancel();
    void kill();

    // The progress plumbing every FFmpegProcess invocation is prefixed with.
    // Order matters: `-progress` must be immediately followed by its value.
    static QStringList progressArguments();
    // Full argument list actually handed to QProcess for `arguments`.
    // Single source of truth for both execution and command preview.
    static QStringList buildInvocationArguments(const QStringList &arguments);

    bool isRunning() const;
    double progress() const;
    State state() const;
    QString lastError() const;
    QString stderrOutput() const;
    int exitCode() const;

    FFmpegProgress currentProgress() const;

    // Parses one `key=value` line from `ffmpeg -progress` output.
    // Updates `progress`; when the line determines an overall fraction
    // (out_time_us with a known duration, or progress=end) the new fraction
    // is written to `fraction` and true is returned.
    static bool parseProgressLine(const QString &line, FFmpegProgress &progress,
                                  double totalDuration, double &fraction);

    // Parses one line from ImageMagick `-monitor` output (e.g. "50% complete").
    // Writes the parsed fraction clamped to [0.0, 0.99] into `fraction` and
    // returns true on match.
    static bool parseMagickMonitorLine(const QString &line, double &fraction);

signals:
    void stateChanged();
    void progressChanged();
    void finished(bool success);
    void logMessage(const QString &message);

private slots:
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onErrorOccurred(QProcess::ProcessError error);

private:
    void setState(State state);
    void emitFinishedOnce(bool success);
    void processStdoutBuffer(bool flushRemainder);
    void processStderrData(const QByteArray &data);
    void processMonitorBuffer(QByteArray &buffer, bool flushRemainder);

    QProcess *m_process = nullptr;
    QTimer *m_killTimer = nullptr;

    State m_state = State::Idle;
    bool m_finishedEmitted = false;
    bool m_cancelRequested = false;
    bool m_shuttingDown = false;
    bool m_useFFmpegProgress = true;
    double m_progress = 0;
    double m_totalDuration = 0;
    QByteArray m_stderrBytes;
    QByteArray m_stderrLineBuffer;
    QString m_stderrOutput;
    FFmpegProgress m_currentProgress;
    QByteArray m_progressBuffer;
};
