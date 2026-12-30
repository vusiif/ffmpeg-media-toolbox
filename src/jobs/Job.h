#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

enum class JobEngine {
    FFmpeg = 0,
    ImageMagick = 1
};

enum class JobType {
    Conversion,
    ImageOperation,
    VideoOperation
};

enum class JobStatus {
    Pending,
    Preparing,
    Running,
    Completed,
    Failed,
    Cancelled
};

enum class JobPriority {
    Low = 0,
    Normal = 1,
    High = 2,
    Urgent = 3
};

struct JobLog {
    QDateTime timestamp;
    QString message;
};

struct JobStep {
    QStringList arguments;
    double duration = 0;
    QString program;
    JobEngine engine = JobEngine::FFmpeg;
    bool hasEngineOverride = false;
};

class Job : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QUuid id READ id CONSTANT)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(JobEngine engine READ engine WRITE setEngine NOTIFY commandChanged)
    Q_PROPERTY(JobType type READ type NOTIFY statusChanged)
    Q_PROPERTY(JobStatus status READ status NOTIFY statusChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY statusChanged)
    Q_PROPERTY(QString commandProgram READ commandProgram NOTIFY commandChanged)
    Q_PROPERTY(QStringList commandArguments READ commandArguments NOTIFY commandChanged)
    Q_PROPERTY(double totalDuration READ totalDuration WRITE setTotalDuration NOTIFY commandChanged)

public:
    explicit Job(QObject *parent = nullptr);

    QUuid id() const;
    void setId(const QUuid &id);
    QString name() const;
    JobEngine engine() const;
    JobType type() const;
    JobStatus status() const;
    double progress() const;
    QString errorMessage() const;

    QString commandProgram() const;
    QStringList commandArguments() const;
    double totalDuration() const;

    void setName(const QString &name);
    void setEngine(JobEngine engine);
    void setType(JobType type);
    void setStatus(JobStatus status);
    void setProgress(double progress);
    void setErrorMessage(const QString &message);
    void setTotalDuration(double duration);

    Q_INVOKABLE void setCommand(const QString &program, const QStringList &arguments);
    void setCommandSequence(const QString &program, const QList<JobStep> &steps,
                            const QMap<QString, QString> &workspaceFiles = {});
    QList<JobStep> commandSteps() const;
    QMap<QString, QString> workspaceFiles() const;
    static QString workspaceToken();
    void setExecutionWorkspace(const QString &path);
    QString executionWorkspace() const;
    QString stagedOutputFile() const;
    void setStagedOutputFile(const QString &fileName);
    Q_INVOKABLE QString commandDisplayString() const;

    QStringList inputFiles() const;
    QString outputFile() const;
    QList<JobLog> logs() const;
    QDateTime startTime() const;
    QDateTime endTime() const;

    void setInputFiles(const QStringList &files);
    void setOutputFile(const QString &file);
    void setStartTime(const QDateTime &dt);
    void setEndTime(const QDateTime &dt);
    void setLogs(const QList<JobLog> &logs);
    void addLog(const QString &message);

    JobPriority priority() const;
    void setPriority(JobPriority priority);
    QString relativeSubPath() const;
    void setRelativeSubPath(const QString &subPath);

    bool autoSoftwareFallback() const;
    void setAutoSoftwareFallback(bool enable);
    bool fallbackAttempted() const;
    void setFallbackAttempted(bool attempted);

    QJsonObject toJson() const;
    static Job* fromJson(const QJsonObject &obj, QObject *parent = nullptr);

signals:
    void nameChanged();
    void statusChanged();
    void progressChanged();
    void commandChanged();
    void priorityChanged();

private:
    QUuid m_id;
    QString m_name;
    JobEngine m_engine = JobEngine::FFmpeg;
    JobType m_type = JobType::Conversion;
    JobStatus m_status = JobStatus::Pending;
    JobPriority m_priority = JobPriority::Normal;
    QString m_relativeSubPath;
    double m_progress = 0;
    QString m_errorMessage;

    QStringList m_inputFiles;
    QString m_outputFile;
    QString m_commandProgram;
    QStringList m_commandArguments;
    QList<JobStep> m_commandSteps;
    QMap<QString, QString> m_workspaceFiles;
    QString m_executionWorkspace;
    QString m_stagedOutputFile;
    double m_totalDuration = 0;
    bool m_autoSoftwareFallback = true;
    bool m_fallbackAttempted = false;
    QList<JobLog> m_logs;
    QDateTime m_startTime;
    QDateTime m_endTime;
};
