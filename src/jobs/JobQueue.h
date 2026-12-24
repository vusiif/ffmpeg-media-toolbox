#pragma once

#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QTemporaryDir>
#include <memory>
#include "Job.h"
#include "JobListModel.h"

class QTimer;

class FFmpegLocator;
class FFmpegCommandBuilder;
class FFmpegProcess;
class MediaProbeService;

class JobQueue : public QObject
{
    Q_OBJECT
    Q_PROPERTY(JobListModel* model READ model CONSTANT)
    Q_PROPERTY(int maxConcurrent READ maxConcurrent WRITE setMaxConcurrent NOTIFY maxConcurrentChanged)
    Q_PROPERTY(bool hasRunningJobs READ hasRunningJobs NOTIFY runningCountChanged)
    Q_PROPERTY(bool isPaused READ isPaused WRITE setPaused NOTIFY queuePausedChanged)

public:
    enum class PostQueueAction {
        None = 0,
        OpenFolder = 1,
        SoundBeep = 2
    };

    explicit JobQueue(const FFmpegLocator *locator, const MediaProbeService *probeService,
                      QObject *parent = nullptr);
    explicit JobQueue(const FFmpegLocator *locator, const MediaProbeService *probeService,
                      QObject *parent, const QString &storagePath);
    ~JobQueue() override;

    JobListModel* model() const;
    int maxConcurrent() const;
    void setMaxConcurrent(int max);
    bool hasRunningJobs() const;

    static QString defaultStoragePath();
    QString storagePath() const;
    void setStoragePath(const QString &path);

    bool loadPersistence();
    bool savePersistence() const;
    void flushPersistence();

    Q_INVOKABLE void addJob(Job *job);
    Q_INVOKABLE void addJobs(const QList<Job*> &jobs);
    Q_INVOKABLE void startNext();
    Q_INVOKABLE void cancelJob(const QString &jobId);
    Q_INVOKABLE void retryJob(const QString &jobId);
    Q_INVOKABLE void clearCompleted();

    bool isPaused() const;
    void setPaused(bool paused);
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();

    Q_INVOKABLE void cancelAll();
    Q_INVOKABLE void retryAllFailed();

    Q_INVOKABLE bool moveJobUp(const QString &jobId);
    Q_INVOKABLE bool moveJobDown(const QString &jobId);
    Q_INVOKABLE bool moveJobToTop(const QString &jobId);

    int pendingJobCount() const;
    int failedJobCount() const;

    PostQueueAction postQueueAction() const;
    void setPostQueueAction(PostQueueAction action);

signals:
    void maxConcurrentChanged();
    void runningCountChanged();
    void queuePausedChanged(bool paused);
    void statsChanged();
    void allJobsFinished();
    void jobFinished(const QString &jobName, bool success);

private slots:
    void onJobFinished(bool success);

private:
    void startJob(Job *job);
    void startStep(Job *job, FFmpegProcess *process);
    void scheduleSavePersistence();
    void scheduleQueuedStartNext();
    int runningJobCount() const;

    const FFmpegLocator *m_locator;
    const MediaProbeService *m_probeService;
    FFmpegCommandBuilder *m_commandBuilder;
    JobListModel *m_model;

    int m_maxConcurrent = 1;
    bool m_isPaused = false;
    bool m_inDispatch = false;
    bool m_dispatchPending = false;
    bool m_queuedDispatchScheduled = false;
    mutable bool m_persistenceDirty = false;
    PostQueueAction m_postAction = PostQueueAction::None;
    QString m_storagePath;
    QTimer *m_saveTimer = nullptr;
    QMap<QUuid, FFmpegProcess*> m_processes;
    struct SequenceState {
        int index = 0;
        std::shared_ptr<QTemporaryDir> workspace;
    };
    QMap<QUuid, SequenceState> m_sequences;
};
