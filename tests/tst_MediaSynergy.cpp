#include <QtTest>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "ffmpeg/FFmpegLocator.h"
#include "jobs/Job.h"
#include "jobs/JobQueue.h"
#include "synergy/MediaSynergyBuilder.h"

class MediaSynergyTest : public QObject
{
    Q_OBJECT

private slots:
    void sanitizeDrawTextStripsAndEscapes();
    void contactSheetRejectsInvalidInputs();
    void contactSheetBuildsDualEnginePlan();
    void overlayCardRejectsInvalidInputs();
    void overlayCardBuildsDualEnginePlanAndPositions();
    void optimizedAnimationRejectsInvalidInputs();
    void optimizedAnimationBuildsGifAndWebpPlans();
    void jobStepPerStepEngineJsonRoundTrip();
    void endToEndDualEnginePipelines();
};

void MediaSynergyTest::sanitizeDrawTextStripsAndEscapes()
{
    const QString raw = QStringLiteral("  @secret\r\nline\x01\x7F 100% 'it\\'s'  ");
    const QString cleaned = MediaSynergyBuilder::sanitizeDrawText(raw);
    QVERIFY(!cleaned.startsWith(QLatin1Char('@')));
    QVERIFY(!cleaned.contains(QLatin1Char('\r')));
    QVERIFY(!cleaned.contains(QLatin1Char('\n')));
    QVERIFY(!cleaned.contains(QChar(0x01)));
    QVERIFY(!cleaned.contains(QChar(0x7F)));
    QVERIFY(cleaned.contains(QStringLiteral("%%")));
    QVERIFY(cleaned.contains(QStringLiteral("\\'")));
    QVERIFY(cleaned.contains(QStringLiteral("\\\\")));
}

void MediaSynergyTest::contactSheetRejectsInvalidInputs()
{
    ContactSheetOptions opts;
    opts.inputVideoPath = QStringLiteral("C:/in/video.mp4");
    opts.outputImagePath = QStringLiteral("C:/out/sheet.png");

    QVERIFY(!MediaSynergyBuilder::buildContactSheet(QString(), QStringLiteral("magick"), opts).valid);
    QVERIFY(!MediaSynergyBuilder::buildContactSheet(QStringLiteral("ffmpeg"), QString(), opts).valid);

    ContactSheetOptions badIn = opts;
    badIn.inputVideoPath = QStringLiteral("@evil.txt");
    QVERIFY(!MediaSynergyBuilder::buildContactSheet(QStringLiteral("ffmpeg"), QStringLiteral("magick"), badIn).valid);

    ContactSheetOptions badOut = opts;
    badOut.outputImagePath = QStringLiteral("mvg:evil.mvg");
    QVERIFY(!MediaSynergyBuilder::buildContactSheet(QStringLiteral("ffmpeg"), QStringLiteral("magick"), badOut).valid);
}

void MediaSynergyTest::contactSheetBuildsDualEnginePlan()
{
    ContactSheetOptions opts;
    opts.inputVideoPath = QStringLiteral("C:/in/video.mp4");
    opts.outputImagePath = QStringLiteral("C:/out/sheet.jpg");
    opts.videoDurationSec = 16.0;
    opts.columns = 4;
    opts.rows = 2;
    opts.tileWidth = 300;
    opts.spacing = 6;
    opts.backgroundColor = QStringLiteral("red; -write evil");
    opts.textColor = QStringLiteral("yellow");
    opts.headerTitle = QStringLiteral("@Demo 50%");
    opts.quality = 88;

    const SynergyJobPlan plan = MediaSynergyBuilder::buildContactSheet(
        QStringLiteral("ffmpeg"), QStringLiteral("magick"), opts);
    QVERIFY(plan.valid);
    QCOMPARE(plan.steps.size(), 2);
    QCOMPARE(plan.totalDuration, 16.0);

    const JobStep &s0 = plan.steps.at(0);
    QCOMPARE(s0.program, QStringLiteral("ffmpeg"));
    QCOMPARE(s0.engine, JobEngine::FFmpeg);
    QVERIFY(s0.hasEngineOverride);
    QVERIFY(s0.arguments.contains(QStringLiteral("8"))); // frames:v = 4*2
    QVERIFY(s0.arguments.join(QLatin1Char(' ')).contains(Job::workspaceToken() + QStringLiteral("/tile_%04d.png")));

    const JobStep &s1 = plan.steps.at(1);
    QCOMPARE(s1.program, QStringLiteral("magick"));
    QCOMPARE(s1.engine, JobEngine::ImageMagick);
    QVERIFY(s1.hasEngineOverride);
    QCOMPARE(s1.arguments.first(), QStringLiteral("montage"));
    QVERIFY(s1.arguments.contains(Job::workspaceToken() + QStringLiteral("/tile_*.png")));
    QVERIFY(s1.arguments.contains(QStringLiteral("4x2")));
    QVERIFY(s1.arguments.contains(QStringLiteral("300x+6+6")));
    QVERIFY(s1.arguments.contains(QStringLiteral("#181818"))); // sanitized fallback
    QVERIFY(s1.arguments.contains(QStringLiteral("-title")));
    const int titleIdx = s1.arguments.indexOf(QStringLiteral("-title"));
    QVERIFY(titleIdx >= 0 && titleIdx + 1 < s1.arguments.size());
    QVERIFY(!s1.arguments.at(titleIdx + 1).startsWith(QLatin1Char('@')));
    QVERIFY(s1.arguments.at(titleIdx + 1).contains(QStringLiteral("%%")));
    QCOMPARE(s1.arguments.last(), plan.outputPath);

    // Zero duration falls back to fps=1.
    opts.videoDurationSec = 0.0;
    const SynergyJobPlan zeroDur = MediaSynergyBuilder::buildContactSheet(
        QStringLiteral("ffmpeg"), QStringLiteral("magick"), opts);
    QVERIFY(zeroDur.valid);
    QVERIFY(zeroDur.steps.at(0).arguments.contains(QStringLiteral("fps=1,scale=300:-2:flags=lanczos")));
}

void MediaSynergyTest::overlayCardRejectsInvalidInputs()
{
    OverlayCardOptions opts;
    opts.inputVideoPath = QStringLiteral("C:/in/video.mp4");
    opts.outputVideoPath = QStringLiteral("C:/out/video.mp4");
    opts.titleText = QStringLiteral("Hello");

    QVERIFY(!MediaSynergyBuilder::buildOverlayCardVideo(QString(), QStringLiteral("magick"), opts).valid);
    QVERIFY(!MediaSynergyBuilder::buildOverlayCardVideo(QStringLiteral("ffmpeg"), QString(), opts).valid);

    OverlayCardOptions noTitle = opts;
    noTitle.titleText = QStringLiteral("   ");
    QVERIFY(!MediaSynergyBuilder::buildOverlayCardVideo(QStringLiteral("ffmpeg"), QStringLiteral("magick"), noTitle).valid);

    OverlayCardOptions badIcon = opts;
    badIcon.iconImagePath = QStringLiteral("https://evil.test/icon.png");
    QVERIFY(!MediaSynergyBuilder::buildOverlayCardVideo(QStringLiteral("ffmpeg"), QStringLiteral("magick"), badIcon).valid);
}

void MediaSynergyTest::overlayCardBuildsDualEnginePlanAndPositions()
{
    OverlayCardOptions opts;
    opts.inputVideoPath = QStringLiteral("C:/in/video.mp4");
    opts.outputVideoPath = QStringLiteral("C:/out/card.mp4");
    opts.videoDurationSec = 10.0;
    opts.titleText = QStringLiteral("Episode 1");
    opts.subtitleText = QStringLiteral("100% Real");
    opts.iconImagePath = QStringLiteral("C:/in/icon.png");
    opts.cardBgColor = QStringLiteral("invalid;bg");
    opts.accentColor = QStringLiteral("#FF5500");
    opts.margin = 20;
    opts.startTimeSec = 1.0;
    opts.endTimeSec = 4.0;
    opts.crf = 18;

    const QList<QPair<QString, QString>> cases = {
        {QStringLiteral("top-left"), QStringLiteral("overlay=20:20:enable='between(t,1.000,4.000)'")},
        {QStringLiteral("top-right"), QStringLiteral("overlay=W-w-20:20:enable='between(t,1.000,4.000)'")},
        {QStringLiteral("bottom-left"), QStringLiteral("overlay=20:H-h-20:enable='between(t,1.000,4.000)'")},
        {QStringLiteral("bottom-right"), QStringLiteral("overlay=W-w-20:H-h-20:enable='between(t,1.000,4.000)'")},
        {QStringLiteral("center"), QStringLiteral("overlay=(W-w)/2:(H-h)/2:enable='between(t,1.000,4.000)'")},
    };

    for (const auto &tc : cases) {
        opts.position = tc.first;
        const SynergyJobPlan plan = MediaSynergyBuilder::buildOverlayCardVideo(
            QStringLiteral("ffmpeg"), QStringLiteral("magick"), opts);
        QVERIFY(plan.valid);
        QCOMPARE(plan.steps.size(), 2);

        const JobStep &cardStep = plan.steps.at(0);
        QCOMPARE(cardStep.engine, JobEngine::ImageMagick);
        QVERIFY(cardStep.hasEngineOverride);
        QCOMPARE(cardStep.program, QStringLiteral("magick"));
        QVERIFY(cardStep.arguments.contains(QStringLiteral("#000000B0"))); // sanitized fallback
        QVERIFY(cardStep.arguments.contains(QStringLiteral("#FF5500")));
        QVERIFY(cardStep.arguments.contains(QStringLiteral("-composite")));
        QVERIFY(cardStep.arguments.contains(QStringLiteral("100%% Real")));
        QCOMPARE(cardStep.arguments.last(),
                 QStringLiteral("PNG32:") + Job::workspaceToken() + QStringLiteral("/overlay_card.png"));

        const JobStep &ffmpegStep = plan.steps.at(1);
        QCOMPARE(ffmpegStep.engine, JobEngine::FFmpeg);
        QVERIFY(ffmpegStep.hasEngineOverride);
        QCOMPARE(ffmpegStep.program, QStringLiteral("ffmpeg"));
        QVERIFY(ffmpegStep.arguments.join(QLatin1Char(' ')).contains(tc.second));
        QVERIFY(ffmpegStep.arguments.contains(QStringLiteral("18")));
    }

    // endTimeSec <= startTimeSec omits enable expression.
    opts.startTimeSec = 2.0;
    opts.endTimeSec = 1.0;
    opts.position = QStringLiteral("top-left");
    const SynergyJobPlan fullPlan = MediaSynergyBuilder::buildOverlayCardVideo(
        QStringLiteral("ffmpeg"), QStringLiteral("magick"), opts);
    QVERIFY(fullPlan.valid);
    QVERIFY(!fullPlan.steps.at(1).arguments.join(QLatin1Char(' ')).contains(QStringLiteral("enable=")));
}

void MediaSynergyTest::optimizedAnimationRejectsInvalidInputs()
{
    OptimizedAnimOptions opts;
    opts.inputVideoPath = QStringLiteral("C:/in/video.mp4");
    opts.outputPath = QStringLiteral("C:/out/anim.gif");
    opts.durationSec = 3.0;

    QVERIFY(!MediaSynergyBuilder::buildOptimizedAnimation(QString(), QStringLiteral("magick"), opts).valid);
    QVERIFY(!MediaSynergyBuilder::buildOptimizedAnimation(QStringLiteral("ffmpeg"), QString(), opts).valid);

    OptimizedAnimOptions badFmt = opts;
    badFmt.format = QStringLiteral("apng");
    QVERIFY(!MediaSynergyBuilder::buildOptimizedAnimation(QStringLiteral("ffmpeg"), QStringLiteral("magick"), badFmt).valid);

    OptimizedAnimOptions badDur = opts;
    badDur.durationSec = 0.0;
    QVERIFY(!MediaSynergyBuilder::buildOptimizedAnimation(QStringLiteral("ffmpeg"), QStringLiteral("magick"), badDur).valid);
}

void MediaSynergyTest::optimizedAnimationBuildsGifAndWebpPlans()
{
    OptimizedAnimOptions opts;
    opts.inputVideoPath = QStringLiteral("C:/in/video.mp4");
    opts.outputPath = QStringLiteral("C:/out/anim.gif");
    opts.startSec = 1.5;
    opts.durationSec = 4.0;
    opts.fps = 10;
    opts.width = 400;
    opts.format = QStringLiteral("gif");
    opts.loopCount = 0;
    opts.maxColors = 64;
    opts.fuzzPercent = 4;
    opts.autoTrim = true;
    opts.sharpen = true;
    opts.saturation = 120;

    const SynergyJobPlan gifPlan = MediaSynergyBuilder::buildOptimizedAnimation(
        QStringLiteral("ffmpeg"), QStringLiteral("magick"), opts);
    QVERIFY(gifPlan.valid);
    QCOMPARE(gifPlan.steps.size(), 2);
    QCOMPARE(gifPlan.steps.at(0).engine, JobEngine::FFmpeg);
    QVERIFY(gifPlan.steps.at(0).arguments.contains(QStringLiteral("-ss")));
    QVERIFY(gifPlan.steps.at(0).arguments.contains(QStringLiteral("fps=10,scale=400:-2:flags=lanczos")));
    QCOMPARE(gifPlan.steps.at(1).engine, JobEngine::ImageMagick);
    QVERIFY(gifPlan.steps.at(1).arguments.contains(QStringLiteral("-delay")));
    QVERIFY(gifPlan.steps.at(1).arguments.contains(QStringLiteral("10"))); // 100 / 10
    QVERIFY(gifPlan.steps.at(1).arguments.contains(QStringLiteral("100,120,100")));
    QVERIFY(gifPlan.steps.at(1).arguments.contains(QStringLiteral("-unsharp")));
    QVERIFY(gifPlan.steps.at(1).arguments.contains(QStringLiteral("-trim")));
    QVERIFY(gifPlan.steps.at(1).arguments.contains(QStringLiteral("4%")));
    QVERIFY(gifPlan.steps.at(1).arguments.contains(QStringLiteral("OptimizePlus")));
    QVERIFY(gifPlan.steps.at(1).arguments.contains(QStringLiteral("64")));

    opts.format = QStringLiteral("webp");
    opts.outputPath = QStringLiteral("C:/out/anim.webp");
    opts.quality = 77;
    const SynergyJobPlan webpPlan = MediaSynergyBuilder::buildOptimizedAnimation(
        QStringLiteral("ffmpeg"), QStringLiteral("magick"), opts);
    QVERIFY(webpPlan.valid);
    QVERIFY(webpPlan.steps.at(1).arguments.contains(QStringLiteral("77")));
    QVERIFY(webpPlan.steps.at(1).arguments.contains(QStringLiteral("webp:method=4")));
    QVERIFY(!webpPlan.steps.at(1).arguments.contains(QStringLiteral("OptimizePlus")));
}

void MediaSynergyTest::jobStepPerStepEngineJsonRoundTrip()
{
    JobStep step1;
    step1.arguments = {QStringLiteral("-i"), QStringLiteral("my file.mp4"), QStringLiteral("out.png")};
    step1.duration = 2.5;
    step1.program = QStringLiteral("ffmpeg");
    step1.engine = JobEngine::FFmpeg;
    step1.hasEngineOverride = true;

    JobStep step2;
    step2.arguments = {QStringLiteral("montage"), QStringLiteral("a.png"), QStringLiteral("b.png")};
    step2.duration = 0.0;
    step2.program = QStringLiteral("magick");
    step2.engine = JobEngine::ImageMagick;
    step2.hasEngineOverride = true;

    JobStep step3;
    step3.arguments = {QStringLiteral("-version")};
    step3.duration = 1.0;

    Job job;
    job.setEngine(JobEngine::FFmpeg);
    job.setCommandSequence(QString(), {step1, step2, step3});

    const QString display = job.commandDisplayString();
    const QStringList lines = display.split(QLatin1Char('\n'));
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(QStringLiteral("-progress")));
    QVERIFY(!lines.at(1).contains(QStringLiteral("-progress")));
    QVERIFY(lines.at(1).startsWith(QStringLiteral("magick montage")));

    const QJsonObject json = job.toJson();
    const QJsonArray stepsArr = json.value(QStringLiteral("commandSteps")).toArray();
    QCOMPARE(stepsArr.size(), 3);
    QCOMPARE(stepsArr.at(0).toObject().value(QStringLiteral("program")).toString(), QStringLiteral("ffmpeg"));
    QCOMPARE(stepsArr.at(0).toObject().value(QStringLiteral("engine")).toInt(), static_cast<int>(JobEngine::FFmpeg));
    QCOMPARE(stepsArr.at(1).toObject().value(QStringLiteral("program")).toString(), QStringLiteral("magick"));
    QCOMPARE(stepsArr.at(1).toObject().value(QStringLiteral("engine")).toInt(), static_cast<int>(JobEngine::ImageMagick));
    QVERIFY(!stepsArr.at(2).toObject().contains(QStringLiteral("program")));
    QVERIFY(!stepsArr.at(2).toObject().contains(QStringLiteral("engine")));

    Job *restored = Job::fromJson(json);
    QVERIFY(restored != nullptr);
    const QList<JobStep> restoredSteps = restored->commandSteps();
    QCOMPARE(restoredSteps.size(), 3);
    QCOMPARE(restoredSteps.at(0).program, QStringLiteral("ffmpeg"));
    QCOMPARE(restoredSteps.at(0).engine, JobEngine::FFmpeg);
    QVERIFY(restoredSteps.at(0).hasEngineOverride);
    QCOMPARE(restoredSteps.at(0).duration, 2.5);
    QCOMPARE(restoredSteps.at(1).program, QStringLiteral("magick"));
    QCOMPARE(restoredSteps.at(1).engine, JobEngine::ImageMagick);
    QVERIFY(restoredSteps.at(1).hasEngineOverride);
    QVERIFY(restoredSteps.at(2).program.isEmpty());
    QVERIFY(!restoredSteps.at(2).hasEngineOverride);
    delete restored;

    // Out-of-range engine override must be ignored cleanly.
    QJsonObject corrupt = json;
    QJsonArray corruptSteps = corrupt.value(QStringLiteral("commandSteps")).toArray();
    QJsonObject s0 = corruptSteps.at(0).toObject();
    s0[QStringLiteral("engine")] = 99;
    corruptSteps[0] = s0;
    corrupt[QStringLiteral("commandSteps")] = corruptSteps;
    Job *clamped = Job::fromJson(corrupt);
    QVERIFY(clamped != nullptr);
    QVERIFY(!clamped->commandSteps().at(0).hasEngineOverride);
    delete clamped;
}

void MediaSynergyTest::endToEndDualEnginePipelines()
{
    const QString ffmpegPath = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    const QString magickPath = QStandardPaths::findExecutable(QStringLiteral("magick"));
    if (ffmpegPath.isEmpty() || magickPath.isEmpty()) {
        QSKIP("ffmpeg or magick not available on PATH");
    }

    FFmpegLocator locator;
    locator.waitForDetection();
    if (!locator.isValid()) {
        QSKIP("FFmpegLocator could not validate ffmpeg/ffprobe");
    }

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString inputVideo = tempDir.filePath(QStringLiteral("input.mp4"));
    QProcess gen;
    gen.start(ffmpegPath, {
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-y"),
        QStringLiteral("-f"), QStringLiteral("lavfi"),
        QStringLiteral("-i"), QStringLiteral("testsrc2=size=320x240:rate=10"),
        QStringLiteral("-t"), QStringLiteral("2"),
        QStringLiteral("-c:v"), QStringLiteral("libx264"),
        QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
        inputVideo
    });
    QVERIFY(gen.waitForFinished(30000));
    QCOMPARE(gen.exitCode(), 0);
    QVERIFY(QFileInfo(inputVideo).size() > 0);

    const QString storagePath = tempDir.filePath(QStringLiteral("synergy_jobs.json"));
    JobQueue queue(&locator, nullptr, nullptr, storagePath);
    queue.setMaxConcurrent(1);

    // 1. ContactSheet (FFmpeg -> ImageMagick)
    const QString sheetOut = tempDir.filePath(QStringLiteral("contact_sheet.png"));
    ContactSheetOptions sheetOpts;
    sheetOpts.inputVideoPath = inputVideo;
    sheetOpts.outputImagePath = sheetOut;
    sheetOpts.videoDurationSec = 2.0;
    sheetOpts.columns = 2;
    sheetOpts.rows = 2;
    sheetOpts.tileWidth = 160;
    sheetOpts.headerTitle = QStringLiteral("Synergy Sheet");
    const SynergyJobPlan sheetPlan = MediaSynergyBuilder::buildContactSheet(ffmpegPath, magickPath, sheetOpts);
    QVERIFY(sheetPlan.valid);

    auto *sheetJob = new Job(&queue);
    sheetJob->setName(QStringLiteral("ContactSheet"));
    sheetJob->setCommandSequence(QString(), sheetPlan.steps, sheetPlan.workspaceFiles);
    sheetJob->setOutputFile(sheetPlan.outputPath);
    sheetJob->setTotalDuration(sheetPlan.totalDuration);

    // 2. OverlayCardVideo (ImageMagick -> FFmpeg)
    const QString cardVideoOut = tempDir.filePath(QStringLiteral("overlay_card.mp4"));
    OverlayCardOptions cardOpts;
    cardOpts.inputVideoPath = inputVideo;
    cardOpts.outputVideoPath = cardVideoOut;
    cardOpts.videoDurationSec = 2.0;
    cardOpts.titleText = QStringLiteral("Synergy Title");
    cardOpts.subtitleText = QStringLiteral("Dual Engine");
    cardOpts.position = QStringLiteral("bottom-left");
    cardOpts.startTimeSec = 0.2;
    cardOpts.endTimeSec = 1.6;
    const SynergyJobPlan cardPlan = MediaSynergyBuilder::buildOverlayCardVideo(ffmpegPath, magickPath, cardOpts);
    QVERIFY(cardPlan.valid);

    auto *cardJob = new Job(&queue);
    cardJob->setName(QStringLiteral("OverlayCard"));
    cardJob->setCommandSequence(QString(), cardPlan.steps, cardPlan.workspaceFiles);
    cardJob->setOutputFile(cardPlan.outputPath);
    cardJob->setTotalDuration(cardPlan.totalDuration);

    // 3. OptimizedAnimation GIF (FFmpeg -> ImageMagick)
    const QString gifOut = tempDir.filePath(QStringLiteral("optimized.gif"));
    OptimizedAnimOptions animOpts;
    animOpts.inputVideoPath = inputVideo;
    animOpts.outputPath = gifOut;
    animOpts.startSec = 0.0;
    animOpts.durationSec = 1.5;
    animOpts.fps = 8;
    animOpts.width = 160;
    animOpts.format = QStringLiteral("gif");
    animOpts.maxColors = 64;
    animOpts.fuzzPercent = 2;
    const SynergyJobPlan animPlan = MediaSynergyBuilder::buildOptimizedAnimation(ffmpegPath, magickPath, animOpts);
    QVERIFY(animPlan.valid);

    auto *animJob = new Job(&queue);
    animJob->setName(QStringLiteral("OptimizedGif"));
    animJob->setCommandSequence(QString(), animPlan.steps, animPlan.workspaceFiles);
    animJob->setOutputFile(animPlan.outputPath);
    animJob->setTotalDuration(animPlan.totalDuration);

    queue.addJobs({sheetJob, cardJob, animJob});

    QTRY_VERIFY_WITH_TIMEOUT(sheetJob->status() == JobStatus::Completed, 60000);
    QTRY_VERIFY_WITH_TIMEOUT(cardJob->status() == JobStatus::Completed, 60000);
    QTRY_VERIFY_WITH_TIMEOUT(animJob->status() == JobStatus::Completed, 60000);

    QVERIFY2(QFileInfo(sheetOut).size() > 0, "Contact sheet output must be non-empty");
    QVERIFY2(QFileInfo(cardVideoOut).size() > 0, "Overlay card video output must be non-empty");
    QVERIFY2(QFileInfo(gifOut).size() > 0, "Optimized GIF output must be non-empty");
}

QTEST_GUILESS_MAIN(MediaSynergyTest)
#include "tst_MediaSynergy.moc"
