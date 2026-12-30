#include "JobQueue.h"
#include "ffmpeg/FFmpegLocator.h"
#include "ffmpeg/FFmpegCommandBuilder.h"
#include "ffmpeg/FFmpegProcess.h"
#include "media/MediaProbeService.h"
#include "i18n/TrId.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaObject>
#include <QPointer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <algorithm>

namespace {
bool isWorkspaceFileName(const QString &name)
{
    return !name.isEmpty() && name != QLatin1String(".") && name != QLatin1String("..") &&
        !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\')) &&
        !name.contains(QLatin1Char(':')) && !name.contains(QChar::Null);
}

QString validateStepEngine(JobEngine engine, const QString &program, const FFmpegLocator *locator)
{
    if (engine == JobEngine::FFmpeg) {
        if (!locator || !locator->isValid()) {
            return QStringLiteral("FFmpeg not found");
        }
        if (program.isEmpty()) {
            return QStringLiteral("Invalid command");
        }
        return {};
    }
    if (engine == JobEngine::ImageMagick) {
        const bool hasPathSep = program.contains(QLatin1Char('/')) ||
                                program.contains(QLatin1Char('\\'));
        if (program.isEmpty() || (hasPathSep && !QFileInfo::exists(program))) {
            return QStringLiteral("ImageMagick not found");
        }
        return {};
    }
    return QStringLiteral("Invalid command");
}

bool isProgressKeyValueLine(const QString &line)
{
    const int eqIdx = line.indexOf(QLatin1Char('='));
    if (eqIdx <= 0) {
        return false;
    }
    const QString key = line.left(eqIdx).trimmed();
    return key == QLatin1String("frame") ||
           key == QLatin1String("fps") ||
           key == QLatin1String("bitrate") ||
           key == QLatin1String("total_size") ||
           key == QLatin1String("out_time_us") ||
           key == QLatin1String("out_time_ms") ||
           key == QLatin1String("out_time") ||
           key == QLatin1String("dup_frames") ||
           key == QLatin1String("drop_frames") ||
           key == QLatin1String("speed") ||
           key == QLatin1String("progress") ||
           key.startsWith(QLatin1String("stream_"));
}
}

QString JobQueue::defaultStoragePath()
{
    const QString appName = QCoreApplication::applicationName();
    if (appName.contains(QLatin1String("test"), Qt::CaseInsensitive) ||
        appName.contains(QLatin1String("tst_"), Qt::CaseInsensitive)) {
        return QString();
    }
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty()) {
        return QString();
    }
    QDir().mkpath(base);
    return QDir(base).filePath(QStringLiteral("jobs.json"));
}

JobQueue::JobQueue(const FFmpegLocator *locator, const MediaProbeService *probeService, QObject *parent)
    : JobQueue(locator, probeService, parent, defaultStoragePath())
{
}

JobQueue::JobQueue(const FFmpegLocator *locator, const MediaProbeService *probeService,
                   QObject *parent, const QString &storagePath)
    : QObject(parent)
    , m_locator(locator)
    , m_probeService(probeService)
    , m_commandBuilder(new FFmpegCommandBuilder(this))
    , m_model(new JobListModel(this))
    , m_storagePath(storagePath)
    , m_saveTimer(new QTimer(this))
{
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(250);
    connect(m_saveTimer, &QTimer::timeout, this, &JobQueue::flushPersistence);

    connect(m_model, &QAbstractItemModel::rowsRemoved, this, [this]() {
        scheduleSavePersistence();
    });

    if (!m_storagePath.isEmpty()) {
        loadPersistence();
    }
}

JobQueue::~JobQueue()
{
    // Gracefully cancel active FFmpeg processes upon queue destruction
    for (auto it = m_processes.begin(); it != m_processes.end(); ++it) {
        if (FFmpegProcess *proc = it.value()) {
            proc->disconnect(this);
            delete proc;
        }
    }
    m_processes.clear();
    m_sequences.clear();
    flushPersistence();
}

JobListModel* JobQueue::model() const { return m_model; }
int JobQueue::maxConcurrent() const { return m_maxConcurrent; }
bool JobQueue::hasRunningJobs() const { return runningJobCount() > 0; }

QString JobQueue::storagePath() const { return m_storagePath; }
void JobQueue::setStoragePath(const QString &path) { m_storagePath = path; }

bool JobQueue::loadPersistence()
{
    if (m_storagePath.isEmpty() || !QFile::exists(m_storagePath)) {
        return false;
    }
    QFile file(m_storagePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray data = file.readAll();
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isArray()) {
        return false;
    }

    const QJsonArray array = doc.array();
    QList<Job*> loadedJobs;
    for (const QJsonValue &val : array) {
        if (!val.isObject()) continue;
        Job *job = Job::fromJson(val.toObject(), this);
        if (job) {
            connect(job, &Job::statusChanged, this, [this]() {
                scheduleSavePersistence();
            });
            loadedJobs.append(job);
        }
    }
    m_model->addJobs(loadedJobs);
    return true;
}

bool JobQueue::savePersistence() const
{
    if (m_storagePath.isEmpty()) {
        return false;
    }

    QFileInfo fi(m_storagePath);
    fi.dir().mkpath(QStringLiteral("."));

    QJsonArray array;
    for (int i = 0; i < m_model->count(); ++i) {
        if (Job *job = m_model->getJob(i)) {
            array.append(job->toJson());
        }
    }

    QJsonDocument doc(array);
    QSaveFile file(m_storagePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(doc.toJson(QJsonDocument::Indented));
    const bool ok = file.commit();
    if (ok) {
        m_persistenceDirty = false;
    }
    return ok;
}

void JobQueue::scheduleSavePersistence()
{
    if (m_storagePath.isEmpty()) {
        return;
    }
    m_persistenceDirty = true;
    if (m_saveTimer && !m_saveTimer->isActive()) {
        m_saveTimer->start();
    }
}

void JobQueue::flushPersistence()
{
    if (m_saveTimer && m_saveTimer->isActive()) {
        m_saveTimer->stop();
    }
    if (m_persistenceDirty) {
        savePersistence();
    }
}

void JobQueue::scheduleQueuedStartNext()
{
    if (m_queuedDispatchScheduled) {
        return;
    }
    m_queuedDispatchScheduled = true;
    QMetaObject::invokeMethod(this, [this]() {
        m_queuedDispatchScheduled = false;
        startNext();
    }, Qt::QueuedConnection);
}

void JobQueue::setMaxConcurrent(int max)
{
    if (max < 1) max = 1;
    if (m_maxConcurrent == max) return;
    m_maxConcurrent = max;
    emit maxConcurrentChanged();
    startNext();
}

void JobQueue::addJob(Job *job)
{
    if (!job) return;
    addJobs({job});
}

void JobQueue::addJobs(const QList<Job*> &jobs)
{
    QList<Job*> validJobs;
    validJobs.reserve(jobs.size());
    for (Job *job : jobs) {
        if (job) {
            validJobs.append(job);
            connect(job, &Job::statusChanged, this, [this]() {
                scheduleSavePersistence();
            });
        }
    }
    if (validJobs.isEmpty()) {
        return;
    }

    m_model->addJobs(validJobs);
    scheduleSavePersistence();
    startNext();
}

bool JobQueue::isPaused() const { return m_isPaused; }
void JobQueue::setPaused(bool paused)
{
    if (m_isPaused == paused) return;
    m_isPaused = paused;
    emit queuePausedChanged(m_isPaused);
    if (!m_isPaused) {
        startNext();
    }
}
void JobQueue::pause() { setPaused(true); }
void JobQueue::resume() { setPaused(false); }

void JobQueue::cancelAll()
{
    bool changed = false;
    for (int i = 0; i < m_model->count(); ++i) {
        Job *job = m_model->getJob(i);
        if (!job) {
            continue;
        }
        const JobStatus s = job->status();
        if (s != JobStatus::Running && s != JobStatus::Pending) {
            continue;
        }
        if (s == JobStatus::Running) {
            auto it = m_processes.find(job->id());
            if (it != m_processes.end()) {
                it.value()->cancel();
            }
        }
        job->setStatus(JobStatus::Cancelled);
        changed = true;
    }
    if (changed) {
        scheduleSavePersistence();
    }
}

void JobQueue::retryAllFailed()
{
    bool changed = false;
    for (int i = 0; i < m_model->count(); ++i) {
        Job *job = m_model->getJob(i);
        if (!job) {
            continue;
        }
        const JobStatus s = job->status();
        if (s != JobStatus::Failed && s != JobStatus::Cancelled) {
            continue;
        }
        job->setStatus(JobStatus::Pending);
        job->setProgress(0);
        job->setErrorMessage({});
        job->setFallbackAttempted(false);
        changed = true;
    }
    if (changed) {
        scheduleSavePersistence();
        startNext();
    }
}

bool JobQueue::moveJobUp(const QString &jobId)
{
    const int idx = m_model->indexOfJob(jobId);
    if (idx > 0) {
        bool ok = m_model->moveJobUp(idx);
        if (ok) scheduleSavePersistence();
        return ok;
    }
    return false;
}

bool JobQueue::moveJobDown(const QString &jobId)
{
    const int idx = m_model->indexOfJob(jobId);
    if (idx >= 0 && idx < m_model->count() - 1) {
        bool ok = m_model->moveJobDown(idx);
        if (ok) scheduleSavePersistence();
        return ok;
    }
    return false;
}

bool JobQueue::moveJobToTop(const QString &jobId)
{
    const int idx = m_model->indexOfJob(jobId);
    if (idx > 0) {
        bool ok = m_model->moveJobToTop(idx);
        if (ok) scheduleSavePersistence();
        return ok;
    }
    return false;
}

int JobQueue::pendingJobCount() const
{
    int count = 0;
    for (int i = 0; i < m_model->count(); ++i) {
        if (Job *job = m_model->getJob(i)) {
            if (job->status() == JobStatus::Pending) count++;
        }
    }
    return count;
}

int JobQueue::failedJobCount() const
{
    int count = 0;
    for (int i = 0; i < m_model->count(); ++i) {
        if (Job *job = m_model->getJob(i)) {
            if (job->status() == JobStatus::Failed) count++;
        }
    }
    return count;
}

JobQueue::PostQueueAction JobQueue::postQueueAction() const { return m_postAction; }
void JobQueue::setPostQueueAction(JobQueue::PostQueueAction action) { m_postAction = action; }

void JobQueue::startNext()
{
    if (m_inDispatch) {
        m_dispatchPending = true;
        scheduleQueuedStartNext();
        return;
    }
    if (m_isPaused) {
        return;
    }
    if (m_processes.size() >= m_maxConcurrent) {
        return;
    }

    m_inDispatch = true;
    m_dispatchPending = false;

    while (!m_isPaused && m_processes.size() < m_maxConcurrent) {
        Job *bestJob = nullptr;
        int bestPriorityVal = -1;

        for (int i = 0; i < m_model->count(); ++i) {
            Job *job = m_model->getJob(i);
            if (!job || job->status() != JobStatus::Pending) {
                continue;
            }
            if (m_processes.contains(job->id())) {
                continue;
            }

            const int prio = static_cast<int>(job->priority());
            if (prio > bestPriorityVal) {
                bestPriorityVal = prio;
                bestJob = job;
            }
        }

        if (!bestJob) {
            break;
        }

        startJob(bestJob);
    }

    m_inDispatch = false;
    if (m_dispatchPending) {
        m_dispatchPending = false;
        scheduleQueuedStartNext();
    }
}

void JobQueue::cancelJob(const QString &jobId)
{
    Job *job = m_model->findJobById(jobId);
    if (!job) return;

    const JobStatus status = job->status();
    if (status != JobStatus::Running && status != JobStatus::Pending) {
        return;
    }

    if (status == JobStatus::Running) {
        auto it = m_processes.find(job->id());
        if (it != m_processes.end()) {
            it.value()->cancel();
        }
    }

    job->setStatus(JobStatus::Cancelled);
    scheduleSavePersistence();
    startNext();
}

void JobQueue::retryJob(const QString &jobId)
{
    Job *job = m_model->findJobById(jobId);
    if (!job) return;

    if (job->status() != JobStatus::Failed && job->status() != JobStatus::Cancelled) {
        return;
    }

    job->setStatus(JobStatus::Pending);
    job->setProgress(0);
    job->setErrorMessage({});
    job->setFallbackAttempted(false);
    scheduleSavePersistence();
    startNext();
}

void JobQueue::clearCompleted()
{
    m_model->clearCompleted();
    scheduleSavePersistence();
}

void JobQueue::startJob(Job *job)
{
    const auto steps = job->commandSteps();
    const QString program = steps.isEmpty()
        ? job->commandProgram()
        : (steps.first().program.isEmpty() ? job->commandProgram() : steps.first().program);
    const JobEngine effectiveEngine = steps.isEmpty()
        ? job->engine()
        : (steps.first().hasEngineOverride ? steps.first().engine : job->engine());

    const QString engineError = validateStepEngine(effectiveEngine, program, m_locator);
    if (!engineError.isEmpty()) {
        job->setStatus(JobStatus::Failed);
        job->setErrorMessage(engineError);
        return;
    }

    if (!job->stagedOutputFile().isEmpty() && steps.isEmpty()) {
        job->setStatus(JobStatus::Failed);
        job->setErrorMessage(QStringLiteral("Invalid command"));
        return;
    }

    if (!steps.isEmpty()) {
        const QString stagedFile = job->stagedOutputFile();
        if (!stagedFile.isEmpty() && (!isWorkspaceFileName(stagedFile) || job->outputFile().isEmpty())) {
            job->setErrorMessage(trId("cut.export.invalidInput"));
            job->setStatus(JobStatus::Failed);
            return;
        }
        // A staged result shares a filesystem with its destination, allowing
        // publish-after-success without exposing a partial output or replacing
        // any existing file. QTemporaryDir owns only this newly created folder.
        const QString root = stagedFile.isEmpty() ? QDir::tempPath() : QFileInfo(job->outputFile()).absolutePath();
        auto workspace = std::make_shared<QTemporaryDir>(
            root + QStringLiteral("/.ffmedia-cut-XXXXXX"));
        QString error;
        if (!workspace->isValid()) {
            error = QStringLiteral("Cannot create export workspace");
        } else {
            const auto files = job->workspaceFiles();
            for (auto it = files.cbegin(); it != files.cend(); ++it) {
                if (!isWorkspaceFileName(it.key())) {
                    error = QStringLiteral("Invalid export workspace filename");
                    break;
                }
                QFile file(workspace->filePath(it.key()));
                QString content = it.value();
                content.replace(Job::workspaceToken(), workspace->path());
                const QByteArray bytes = content.toUtf8();
                if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.flush()) {
                    error = QStringLiteral("Cannot prepare export workspace: %1").arg(file.errorString());
                    break;
                }
            }
        }
        if (!error.isEmpty()) {
            job->setErrorMessage(error);
            job->addLog(error);
            job->setStatus(JobStatus::Failed);
            return;
        }
        m_sequences[job->id()] = {0, workspace};
        job->setExecutionWorkspace(workspace->path());
    }

    job->setStatus(JobStatus::Running);
    job->setProgress(0);
    job->addLog(QStringLiteral("Starting: %1").arg(job->commandDisplayString()));

    // Retry-after-cancel can race the previous process's wind-down. Detach and
    // dispose of any stale process so it can never touch this job again.
    if (FFmpegProcess *stale = m_processes.take(job->id())) {
        stale->disconnect(this);
        stale->kill();
        stale->deleteLater();
    }

    FFmpegProcess *process = new FFmpegProcess(this);

    // The job can be cleared while its process is still winding down
    // (cancel + clear), so the handlers must not assume it is alive.
    const QPointer<Job> guard = job;
    connect(process, &FFmpegProcess::progressChanged, this, [this, guard, process]() {
        if (!guard || guard->status() != JobStatus::Running) return;
        const auto steps = guard->commandSteps();
        const double progress = steps.isEmpty() ? process->progress()
            : (m_sequences.value(guard->id()).index + process->progress()) / steps.size();
        guard->setProgress(progress);
    });

    connect(process, &FFmpegProcess::logMessage, this, [guard](const QString &msg) {
        if (guard && !isProgressKeyValueLine(msg)) {
            guard->addLog(msg);
        }
    });

    connect(process, &FFmpegProcess::finished, this, &JobQueue::onJobFinished);

    m_processes[job->id()] = process;
    emit runningCountChanged();

    startStep(job, process);
}

void JobQueue::startStep(Job *job, FFmpegProcess *process)
{
    const auto steps = job->commandSteps();
    if (steps.isEmpty()) {
        const bool useFFmpegProgress = (job->engine() == JobEngine::FFmpeg);
        process->start(job->commandProgram(), job->commandArguments(),
                       job->totalDuration(), useFFmpegProgress);
        return;
    }
    const auto state = m_sequences.value(job->id());
    const JobStep &step = steps.at(state.index);
    const QString stepProgram = step.program.isEmpty() ? job->commandProgram() : step.program;
    const JobEngine stepEngine = step.hasEngineOverride ? step.engine : job->engine();
    const QString engineError = validateStepEngine(stepEngine, stepProgram, m_locator);
    if (!engineError.isEmpty()) {
        job->addLog(QStringLiteral("Step %1/%2 failed validation: %3")
                        .arg(state.index + 1).arg(steps.size()).arg(engineError));
        job->setErrorMessage(engineError);
        job->setStatus(JobStatus::Failed);
        return;
    }
    const bool useFFmpegProgress = (stepEngine == JobEngine::FFmpeg);
    QStringList arguments = step.arguments;
    for (QString &argument : arguments) {
        argument.replace(Job::workspaceToken(), state.workspace->path());
    }
    job->addLog(QStringLiteral("Step %1/%2: %3 %4")
                    .arg(state.index + 1).arg(steps.size())
                    .arg(stepProgram, arguments.join(QLatin1Char(' '))));
    process->start(stepProgram, arguments, step.duration, useFFmpegProgress);
}

void JobQueue::onJobFinished(bool success)
{
    FFmpegProcess *process = qobject_cast<FFmpegProcess*>(sender());
    if (!process) return;

    auto it = std::find_if(m_processes.begin(), m_processes.end(),
                           [process](FFmpegProcess *p) { return p == process; });
    if (it == m_processes.end()) {
        // Duplicate or stale emission (e.g. a superseded winding-down
        // process): accounting must not run twice for one process.
        return;
    }
    const QUuid jobId = it.key();

    Job *job = m_model->findJobById(jobId.toString());
    QString publicationError;
    if (job && success && job->status() == JobStatus::Running &&
        m_sequences.contains(jobId) &&
        m_sequences[jobId].index + 1 < job->commandSteps().size()) {
        const int nextIndex = m_sequences[jobId].index + 1;
        const JobStep &nextStep = job->commandSteps().at(nextIndex);
        const QString nextProgram = nextStep.program.isEmpty() ? job->commandProgram() : nextStep.program;
        const JobEngine nextEngine = nextStep.hasEngineOverride ? nextStep.engine : job->engine();
        const QString stepError = validateStepEngine(nextEngine, nextProgram, m_locator);
        if (stepError.isEmpty()) {
            m_sequences[jobId].index = nextIndex;
            startStep(job, process);
            return;
        }
        success = false;
        publicationError = stepError;
    }
    if (job && success && job->status() == JobStatus::Running && !job->stagedOutputFile().isEmpty()) {
        const auto state = m_sequences.value(jobId);
        QFile result(state.workspace->filePath(job->stagedOutputFile()));
        if (!result.rename(job->outputFile())) {
            success = false;
            publicationError = trId("cut.export.publishFailed") + QLatin1Char('\n') + result.errorString();
        }
    }
    if (job) {
        const JobStatus status = job->status();
        if (status == JobStatus::Cancelled) {
            // Cancellation stays Cancelled through terminate/kill/finished.
            job->addLog(QStringLiteral("Cancelled"));
        } else if (status == JobStatus::Pending) {
            // Retried while the old process wound down; leave it Pending so
            // startNext() can launch a fresh process for it.
        } else if (success) {
            job->setStatus(JobStatus::Completed);
            job->setProgress(1.0);
            job->addLog(QStringLiteral("Completed successfully"));
        } else {
            JobEngine activeStepEngine = job->engine();
            if (!job->commandSteps().isEmpty() && m_sequences.contains(jobId)) {
                const int idx = m_sequences.value(jobId).index;
                if (idx >= 0 && idx < job->commandSteps().size()) {
                    const JobStep &step = job->commandSteps().at(idx);
                    activeStepEngine = step.hasEngineOverride ? step.engine : job->engine();
                }
            }
            if (activeStepEngine == JobEngine::FFmpeg && job->commandSteps().isEmpty() &&
                job->autoSoftwareFallback() && !job->fallbackAttempted()) {
                QStringList fallbackArgs;
                if (FFmpegCommandBuilder::canFallbackToSoftware(job->commandArguments(), &fallbackArgs)) {
                    job->setFallbackAttempted(true);
                    job->setCommand(job->commandProgram(), fallbackArgs);
                    job->setStatus(JobStatus::Pending);
                    job->setProgress(0);
                    job->addLog(QStringLiteral("Hardware acceleration failed. Automatically falling back to software encoding (%1)...")
                                    .arg(job->commandDisplayString()));
                    m_processes.remove(jobId);
                    process->deleteLater();
                    emit runningCountChanged();
                    scheduleSavePersistence();
                    scheduleQueuedStartNext();
                    return;
                }
            }

            job->setStatus(JobStatus::Failed);
            job->setErrorMessage(publicationError.isEmpty() ? process->stderrOutput() : publicationError);
            job->addLog(QStringLiteral("Failed: %1").arg(job->errorMessage()));
        }
    }

    const QString jobName = job ? job->name() : QString();
    m_processes.remove(jobId);
    m_sequences.remove(jobId);
    process->deleteLater();

    emit runningCountChanged();
    emit jobFinished(jobName, success);

    bool noActiveJobs = m_processes.isEmpty();
    for (int i = 0; i < m_model->count(); ++i) {
        Job *j = m_model->getJob(i);
        if (!j) continue;
        const JobStatus status = j->status();
        if (status == JobStatus::Running || status == JobStatus::Pending) {
            noActiveJobs = false;
            break;
        }
    }
    if (noActiveJobs) {
        emit allJobsFinished();
        if (m_postAction == PostQueueAction::OpenFolder) {
            QString outDir;
            for (int i = m_model->count() - 1; i >= 0; --i) {
                if (Job *j = m_model->getJob(i)) {
                    if (j->status() == JobStatus::Completed && !j->outputFile().isEmpty()) {
                        outDir = QFileInfo(j->outputFile()).absolutePath();
                        break;
                    }
                }
            }
            if (!outDir.isEmpty() && QDir(outDir).exists()) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(outDir));
            }
        } else if (m_postAction == PostQueueAction::SoundBeep) {
            QApplication::beep();
        }
    }

    scheduleSavePersistence();
    if (m_inDispatch) {
        m_dispatchPending = true;
        scheduleQueuedStartNext();
    } else {
        startNext();
    }
}

int JobQueue::runningJobCount() const
{
    // Live processes are the real concurrency unit: a cancelled job whose
    // process is still terminating must keep occupying its slot.
    return m_processes.size();
}
