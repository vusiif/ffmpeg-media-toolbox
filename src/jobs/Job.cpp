#include "Job.h"

#include "ffmpeg/FFmpegProcess.h"

Job::Job(QObject *parent)
    : QObject(parent)
    , m_id(QUuid::createUuid())
{
}

QUuid Job::id() const { return m_id; }
void Job::setId(const QUuid &id) { m_id = id; }
QString Job::name() const { return m_name; }
JobEngine Job::engine() const { return m_engine; }
JobType Job::type() const { return m_type; }
JobStatus Job::status() const { return m_status; }
double Job::progress() const { return m_progress; }
QString Job::errorMessage() const { return m_errorMessage; }

QString Job::commandProgram() const { return m_commandProgram; }
QStringList Job::commandArguments() const { return m_commandArguments; }
double Job::totalDuration() const { return m_totalDuration; }

void Job::setName(const QString &name)
{
    if (m_name == name) return;
    m_name = name;
    emit nameChanged();
}

void Job::setEngine(JobEngine engine)
{
    if (m_engine == engine) return;
    m_engine = engine;
    emit commandChanged();
}

void Job::setType(JobType type) { m_type = type; }

void Job::setStatus(JobStatus status)
{
    if (m_status == status) return;
    m_status = status;
    if (status == JobStatus::Running && m_startTime.isNull()) {
        m_startTime = QDateTime::currentDateTime();
    }
    if (status == JobStatus::Completed || status == JobStatus::Failed || status == JobStatus::Cancelled) {
        m_endTime = QDateTime::currentDateTime();
    }
    emit statusChanged();
}

void Job::setProgress(double progress)
{
    if (qFuzzyCompare(m_progress, progress)) return;
    m_progress = progress;
    emit progressChanged();
}

void Job::setErrorMessage(const QString &message) { m_errorMessage = message; }
void Job::setTotalDuration(double duration) { m_totalDuration = duration; emit commandChanged(); }

void Job::setCommand(const QString &program, const QStringList &arguments)
{
    m_commandSteps.clear();
    m_workspaceFiles.clear();
    m_executionWorkspace.clear();
    m_stagedOutputFile.clear();
    m_commandProgram = program;
    m_commandArguments = arguments;
    emit commandChanged();
}

void Job::setCommandSequence(const QString &program, const QList<JobStep> &steps,
                             const QMap<QString, QString> &workspaceFiles)
{
    m_commandProgram = program;
    m_commandSteps = steps;
    m_workspaceFiles = workspaceFiles;
    m_executionWorkspace.clear();
    m_stagedOutputFile.clear();
    m_commandArguments = steps.isEmpty() ? QStringList() : steps.last().arguments;
    emit commandChanged();
}

QList<JobStep> Job::commandSteps() const { return m_commandSteps; }
QMap<QString, QString> Job::workspaceFiles() const { return m_workspaceFiles; }
QString Job::workspaceToken() { return QStringLiteral("{ffmedia_workspace}"); }
QString Job::executionWorkspace() const { return m_executionWorkspace; }
QString Job::stagedOutputFile() const { return m_stagedOutputFile; }
void Job::setStagedOutputFile(const QString &fileName) { m_stagedOutputFile = fileName; }
void Job::setExecutionWorkspace(const QString &path)
{
    m_executionWorkspace = path;
    emit commandChanged();
}

QString Job::commandDisplayString() const
{
    // Preview must match what JobQueue/FFmpegProcess actually executes,
    // progress plumbing included (AI_PLAN §34).
    QStringList commands;
    const QList<JobStep> steps = m_commandSteps.isEmpty()
        ? QList<JobStep>{{m_commandArguments, m_totalDuration}} : m_commandSteps;
    for (const JobStep &step : steps) {
        const QString stepProgram = step.program.isEmpty() ? m_commandProgram : step.program;
        const JobEngine stepEngine = step.hasEngineOverride ? step.engine : m_engine;
        QStringList parts;
        parts << stepProgram;
        const QStringList invocationArgs = (stepEngine == JobEngine::FFmpeg)
            ? FFmpegProcess::buildInvocationArguments(step.arguments)
            : step.arguments;
        for (QString arg : invocationArgs) {
            if (!m_executionWorkspace.isEmpty()) arg.replace(workspaceToken(), m_executionWorkspace);
            if (arg.contains(QLatin1Char(' '))) {
                parts << QStringLiteral("\"%1\"").arg(arg);
            } else {
                parts << arg;
            }
        }
        commands << parts.join(QLatin1Char(' '));
    }
    return commands.join(QLatin1Char('\n'));
}

QStringList Job::inputFiles() const { return m_inputFiles; }
QString Job::outputFile() const { return m_outputFile; }
QList<JobLog> Job::logs() const { return m_logs; }
QDateTime Job::startTime() const { return m_startTime; }
QDateTime Job::endTime() const { return m_endTime; }

void Job::setInputFiles(const QStringList &files) { m_inputFiles = files; }
void Job::setOutputFile(const QString &file) { m_outputFile = file; }
void Job::setStartTime(const QDateTime &dt) { m_startTime = dt; }
void Job::setEndTime(const QDateTime &dt) { m_endTime = dt; }
void Job::setLogs(const QList<JobLog> &logs) { m_logs = logs; }

void Job::addLog(const QString &message)
{
    m_logs.append({QDateTime::currentDateTime(), message});
    if (m_logs.size() > 10000) {
        m_logs.removeFirst();
    }
}

JobPriority Job::priority() const { return m_priority; }
void Job::setPriority(JobPriority priority)
{
    if (m_priority != priority) {
        m_priority = priority;
        emit priorityChanged();
    }
}

QString Job::relativeSubPath() const { return m_relativeSubPath; }
void Job::setRelativeSubPath(const QString &subPath) { m_relativeSubPath = subPath; }

bool Job::autoSoftwareFallback() const { return m_autoSoftwareFallback; }
void Job::setAutoSoftwareFallback(bool enable) { m_autoSoftwareFallback = enable; }
bool Job::fallbackAttempted() const { return m_fallbackAttempted; }
void Job::setFallbackAttempted(bool attempted) { m_fallbackAttempted = attempted; }

QJsonObject Job::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = m_id.toString(QUuid::WithoutBraces);
    obj[QStringLiteral("name")] = m_name;
    obj[QStringLiteral("engine")] = static_cast<int>(m_engine);
    obj[QStringLiteral("type")] = static_cast<int>(m_type);
    obj[QStringLiteral("status")] = static_cast<int>(m_status);
    obj[QStringLiteral("progress")] = m_progress;
    obj[QStringLiteral("errorMessage")] = m_errorMessage;
    obj[QStringLiteral("commandProgram")] = m_commandProgram;

    QJsonArray args;
    for (const QString &arg : m_commandArguments) {
        args.append(arg);
    }
    obj[QStringLiteral("commandArguments")] = args;
    obj[QStringLiteral("totalDuration")] = m_totalDuration;
    QJsonArray steps;
    for (const JobStep &step : m_commandSteps) {
        QJsonObject stepObj{
            {QStringLiteral("arguments"), QJsonArray::fromStringList(step.arguments)},
            {QStringLiteral("duration"), step.duration}
        };
        if (!step.program.isEmpty()) {
            stepObj[QStringLiteral("program")] = step.program;
        }
        if (step.hasEngineOverride) {
            stepObj[QStringLiteral("engine")] = static_cast<int>(step.engine);
        }
        steps.append(stepObj);
    }
    obj[QStringLiteral("commandSteps")] = steps;
    QJsonObject files;
    for (auto it = m_workspaceFiles.cbegin(); it != m_workspaceFiles.cend(); ++it) {
        files[it.key()] = it.value();
    }
    obj[QStringLiteral("workspaceFiles")] = files;
    obj[QStringLiteral("stagedOutputFile")] = m_stagedOutputFile;

    QJsonArray inputs;
    for (const QString &in : m_inputFiles) {
        inputs.append(in);
    }
    obj[QStringLiteral("inputFiles")] = inputs;
    obj[QStringLiteral("outputFile")] = m_outputFile;
    obj[QStringLiteral("priority")] = static_cast<int>(m_priority);
    obj[QStringLiteral("relativeSubPath")] = m_relativeSubPath;
    obj[QStringLiteral("autoSoftwareFallback")] = m_autoSoftwareFallback;
    obj[QStringLiteral("fallbackAttempted")] = m_fallbackAttempted;

    if (m_startTime.isValid()) {
        obj[QStringLiteral("startTime")] = m_startTime.toString(Qt::ISODate);
    }
    if (m_endTime.isValid()) {
        obj[QStringLiteral("endTime")] = m_endTime.toString(Qt::ISODate);
    }

    QJsonArray logsArray;
    constexpr int kMaxPersistedLogs = 200;
    const int startIdx = qMax(0, m_logs.size() - kMaxPersistedLogs);
    for (int i = startIdx; i < m_logs.size(); ++i) {
        const JobLog &log = m_logs.at(i);
        QJsonObject logObj;
        logObj[QStringLiteral("time")] = log.timestamp.toString(Qt::ISODate);
        logObj[QStringLiteral("msg")] = log.message;
        logsArray.append(logObj);
    }
    obj[QStringLiteral("logs")] = logsArray;

    return obj;
}

Job* Job::fromJson(const QJsonObject &obj, QObject *parent)
{
    auto *job = new Job(parent);

    const QString idStr = obj.value(QStringLiteral("id")).toString();
    if (!idStr.isEmpty()) {
        const QUuid id = QUuid::fromString(idStr);
        if (!id.isNull()) {
            job->setId(id);
        }
    }

    job->setName(obj.value(QStringLiteral("name")).toString());
    const int engineInt = obj.value(QStringLiteral("engine")).toInt(static_cast<int>(JobEngine::FFmpeg));
    const JobEngine engine = (engineInt >= static_cast<int>(JobEngine::FFmpeg) &&
                              engineInt <= static_cast<int>(JobEngine::ImageMagick))
        ? static_cast<JobEngine>(engineInt)
        : JobEngine::FFmpeg;
    job->setEngine(engine);

    const int typeInt = obj.value(QStringLiteral("type")).toInt(static_cast<int>(JobType::Conversion));
    const JobType type = (typeInt >= static_cast<int>(JobType::Conversion) &&
                          typeInt <= static_cast<int>(JobType::VideoOperation))
        ? static_cast<JobType>(typeInt)
        : JobType::Conversion;
    job->setType(type);

    const int statusInt = obj.value(QStringLiteral("status")).toInt(static_cast<int>(JobStatus::Pending));
    JobStatus status = (statusInt >= static_cast<int>(JobStatus::Pending) &&
                        statusInt <= static_cast<int>(JobStatus::Cancelled))
        ? static_cast<JobStatus>(statusInt)
        : JobStatus::Pending;
    QString errMsg = obj.value(QStringLiteral("errorMessage")).toString();
    // If the job was Running or Preparing when the application exited, mark as Cancelled/Interrupted
    if (status == JobStatus::Running || status == JobStatus::Preparing) {
        status = JobStatus::Cancelled;
        if (errMsg.isEmpty()) {
            errMsg = QStringLiteral("Session interrupted by application exit");
        }
    }
    job->setStatus(status);
    job->setErrorMessage(errMsg);

    job->setProgress(obj.value(QStringLiteral("progress")).toDouble(0.0));
    job->setTotalDuration(obj.value(QStringLiteral("totalDuration")).toDouble(0.0));
    job->setOutputFile(obj.value(QStringLiteral("outputFile")).toString());
    const int prioInt = obj.value(QStringLiteral("priority")).toInt(static_cast<int>(JobPriority::Normal));
    const JobPriority prio = (prioInt >= static_cast<int>(JobPriority::Low) &&
                              prioInt <= static_cast<int>(JobPriority::Urgent))
        ? static_cast<JobPriority>(prioInt)
        : JobPriority::Normal;
    job->setPriority(prio);
    job->setRelativeSubPath(obj.value(QStringLiteral("relativeSubPath")).toString());
    job->setAutoSoftwareFallback(obj.value(QStringLiteral("autoSoftwareFallback")).toBool(true));
    job->setFallbackAttempted(obj.value(QStringLiteral("fallbackAttempted")).toBool(false));

    QStringList inputs;
    const QJsonArray inputsArr = obj.value(QStringLiteral("inputFiles")).toArray();
    for (const auto &val : inputsArr) {
        inputs.append(val.toString());
    }
    job->setInputFiles(inputs);

    const QString prog = obj.value(QStringLiteral("commandProgram")).toString();
    QStringList args;
    const QJsonArray argsArr = obj.value(QStringLiteral("commandArguments")).toArray();
    for (const auto &val : argsArr) {
        args.append(val.toString());
    }
    job->setCommand(prog, args);
    QList<JobStep> steps;
    for (const QJsonValue &value : obj.value(QStringLiteral("commandSteps")).toArray()) {
        const QJsonObject step = value.toObject();
        QStringList arguments;
        for (const QJsonValue &arg : step.value(QStringLiteral("arguments")).toArray()) {
            arguments << arg.toString();
        }
        JobStep jobStep;
        jobStep.arguments = arguments;
        jobStep.duration = step.value(QStringLiteral("duration")).toDouble();
        jobStep.program = step.value(QStringLiteral("program")).toString();
        if (step.contains(QStringLiteral("engine"))) {
            const int stepEngineInt = step.value(QStringLiteral("engine")).toInt(-1);
            if (stepEngineInt >= static_cast<int>(JobEngine::FFmpeg) &&
                stepEngineInt <= static_cast<int>(JobEngine::ImageMagick)) {
                jobStep.engine = static_cast<JobEngine>(stepEngineInt);
                jobStep.hasEngineOverride = true;
            }
        }
        steps.append(jobStep);
    }
    if (!steps.isEmpty()) {
        QMap<QString, QString> files;
        const auto jsonFiles = obj.value(QStringLiteral("workspaceFiles")).toObject();
        for (auto it = jsonFiles.begin(); it != jsonFiles.end(); ++it) {
            files[it.key()] = it.value().toString();
        }
        job->setCommandSequence(prog, steps, files);
    }
    job->setStagedOutputFile(obj.value(QStringLiteral("stagedOutputFile")).toString());

    if (obj.contains(QStringLiteral("startTime"))) {
        job->setStartTime(QDateTime::fromString(obj.value(QStringLiteral("startTime")).toString(), Qt::ISODate));
    }
    if (obj.contains(QStringLiteral("endTime"))) {
        job->setEndTime(QDateTime::fromString(obj.value(QStringLiteral("endTime")).toString(), Qt::ISODate));
    }

    QList<JobLog> logs;
    const QJsonArray logsArr = obj.value(QStringLiteral("logs")).toArray();
    for (const auto &val : logsArr) {
        const QJsonObject logObj = val.toObject();
        JobLog log;
        log.timestamp = QDateTime::fromString(logObj.value(QStringLiteral("time")).toString(), Qt::ISODate);
        log.message = logObj.value(QStringLiteral("msg")).toString();
        logs.append(log);
    }
    job->setLogs(logs);

    return job;
}
