#include "MediaSynergyBuilder.h"

#include "magick/MagickCommandBuilder.h"

namespace {

QString validateToolPath(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty() ||
        trimmed.contains(QChar::Null) ||
        trimmed.contains(QLatin1Char('\r')) ||
        trimmed.contains(QLatin1Char('\n'))) {
        return {};
    }
    return trimmed;
}

QString overlayPositionExpr(const QString &position, int margin)
{
    const QString pos = position.trimmed().toLower();
    if (pos == QLatin1String("top-left")) {
        return QStringLiteral("%1:%1").arg(margin);
    }
    if (pos == QLatin1String("top-right")) {
        return QStringLiteral("W-w-%1:%1").arg(margin);
    }
    if (pos == QLatin1String("bottom-right")) {
        return QStringLiteral("W-w-%1:H-h-%1").arg(margin);
    }
    if (pos == QLatin1String("center")) {
        return QStringLiteral("(W-w)/2:(H-h)/2");
    }
    return QStringLiteral("%1:H-h-%1").arg(margin);
}

SynergyJobPlan invalidPlan(const QString &error)
{
    SynergyJobPlan plan;
    plan.valid = false;
    plan.error = error;
    return plan;
}

} // namespace

QString MediaSynergyBuilder::sanitizeDrawText(const QString &text)
{
    QString cleaned;
    cleaned.reserve(text.size() + 8);
    for (const QChar ch : text) {
        if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n')) {
            cleaned.append(QLatin1Char(' '));
            continue;
        }
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F) {
            continue;
        }
        if (ch == QLatin1Char('%')) {
            cleaned.append(QStringLiteral("%%"));
        } else if (ch == QLatin1Char('\\')) {
            cleaned.append(QStringLiteral("\\\\"));
        } else if (ch == QLatin1Char('\'')) {
            cleaned.append(QStringLiteral("\\'"));
        } else {
            cleaned.append(ch);
        }
    }
    cleaned = cleaned.trimmed();
    // Neutralize leading '@' so ImageMagick cannot treat text as a filename.
    if (cleaned.startsWith(QLatin1Char('@'))) {
        cleaned.prepend(QLatin1Char(' '));
    }
    return cleaned;
}

SynergyJobPlan MediaSynergyBuilder::buildContactSheet(const QString &ffmpegPath,
                                                      const QString &magickPath,
                                                      const ContactSheetOptions &opts)
{
    const QString ffmpeg = validateToolPath(ffmpegPath);
    const QString magick = validateToolPath(magickPath);
    if (ffmpeg.isEmpty()) {
        return invalidPlan(QStringLiteral("FFmpeg path is empty"));
    }
    if (magick.isEmpty()) {
        return invalidPlan(QStringLiteral("ImageMagick path is empty"));
    }

    const QString inputPath = MagickCommandBuilder::sanitizeInputPath(opts.inputVideoPath);
    const QString outputPath = MagickCommandBuilder::sanitizeInputPath(opts.outputImagePath);
    if (inputPath.isEmpty()) {
        return invalidPlan(QStringLiteral("Invalid input video path"));
    }
    if (outputPath.isEmpty()) {
        return invalidPlan(QStringLiteral("Invalid output image path"));
    }

    const int cols = qBound(1, opts.columns, 16);
    const int rows = qBound(1, opts.rows, 16);
    const int frameCount = cols * rows;
    const int tileW = qBound(64, opts.tileWidth, 1920);
    const int spacing = qBound(0, opts.spacing, 128);
    const int quality = qBound(1, opts.quality, 100);
    const QString bg = MagickCommandBuilder::sanitizeColor(opts.backgroundColor, QStringLiteral("#181818"));
    const QString textCol = MagickCommandBuilder::sanitizeColor(opts.textColor, QStringLiteral("white"));
    const double durationSec = qMax(0.0, opts.videoDurationSec);

    const QString ws = Job::workspaceToken();
    const QString tilePattern = ws + QStringLiteral("/tile_%04d.png");
    const QString tileGlob = ws + QStringLiteral("/tile_*.png");

    QString filterExpr;
    if (durationSec > 0.0) {
        const double rate = qMax(0.01, static_cast<double>(frameCount) / qMax(1.0, durationSec));
        filterExpr = QStringLiteral("fps=%1,scale=%2:-2:flags=lanczos").arg(rate, 0, 'f', 4).arg(tileW);
    } else {
        filterExpr = QStringLiteral("fps=1,scale=%1:-2:flags=lanczos").arg(tileW);
    }

    JobStep extractStep;
    extractStep.program = ffmpeg;
    extractStep.engine = JobEngine::FFmpeg;
    extractStep.hasEngineOverride = true;
    extractStep.duration = durationSec;
    extractStep.arguments = {
        QStringLiteral("-y"),
        QStringLiteral("-i"), inputPath,
        QStringLiteral("-vf"), filterExpr,
        QStringLiteral("-frames:v"), QString::number(frameCount),
        tilePattern
    };

    JobStep montageStep;
    montageStep.program = magick;
    montageStep.engine = JobEngine::ImageMagick;
    montageStep.hasEngineOverride = true;
    montageStep.duration = 0.0;
    montageStep.arguments = {
        QStringLiteral("montage"),
        tileGlob,
        QStringLiteral("-tile"), QStringLiteral("%1x%2").arg(cols).arg(rows),
        QStringLiteral("-geometry"), QStringLiteral("%1x+%2+%2").arg(tileW).arg(spacing),
        QStringLiteral("-background"), bg,
        QStringLiteral("-border"), QStringLiteral("2"),
        QStringLiteral("-bordercolor"), QStringLiteral("#303030")
    };
    const QString safeTitle = sanitizeDrawText(opts.headerTitle);
    if (!safeTitle.isEmpty()) {
        montageStep.arguments << QStringLiteral("-fill") << textCol
                              << QStringLiteral("-pointsize") << QStringLiteral("22")
                              << QStringLiteral("-title") << safeTitle;
    }
    montageStep.arguments << QStringLiteral("-quality") << QString::number(quality)
                          << outputPath;

    SynergyJobPlan plan;
    plan.valid = true;
    plan.steps = {extractStep, montageStep};
    plan.outputPath = outputPath;
    plan.totalDuration = durationSec;
    return plan;
}

SynergyJobPlan MediaSynergyBuilder::buildOverlayCardVideo(const QString &ffmpegPath,
                                                          const QString &magickPath,
                                                          const OverlayCardOptions &opts)
{
    const QString ffmpeg = validateToolPath(ffmpegPath);
    const QString magick = validateToolPath(magickPath);
    if (ffmpeg.isEmpty()) {
        return invalidPlan(QStringLiteral("FFmpeg path is empty"));
    }
    if (magick.isEmpty()) {
        return invalidPlan(QStringLiteral("ImageMagick path is empty"));
    }

    const QString inputPath = MagickCommandBuilder::sanitizeInputPath(opts.inputVideoPath);
    const QString outputPath = MagickCommandBuilder::sanitizeInputPath(opts.outputVideoPath);
    if (inputPath.isEmpty()) {
        return invalidPlan(QStringLiteral("Invalid input video path"));
    }
    if (outputPath.isEmpty()) {
        return invalidPlan(QStringLiteral("Invalid output video path"));
    }

    const QString safeTitle = sanitizeDrawText(opts.titleText);
    if (safeTitle.isEmpty()) {
        return invalidPlan(QStringLiteral("Overlay card title is empty"));
    }
    const QString safeSub = sanitizeDrawText(opts.subtitleText);

    QString safeIcon;
    if (!opts.iconImagePath.trimmed().isEmpty()) {
        safeIcon = MagickCommandBuilder::sanitizeInputPath(opts.iconImagePath);
        if (safeIcon.isEmpty()) {
            return invalidPlan(QStringLiteral("Invalid overlay icon path"));
        }
    }

    const int cardW = qBound(120, opts.cardWidth, 3840);
    const int cardH = qBound(48, opts.cardHeight, 2160);
    const int radius = qBound(0, opts.cornerRadius, qMin(cardW, cardH) / 2);
    const int margin = qBound(0, opts.margin, 1000);
    const int crf = qBound(0, opts.crf, 51);
    const QString bg = MagickCommandBuilder::sanitizeColor(opts.cardBgColor, QStringLiteral("#000000B0"));
    const QString textCol = MagickCommandBuilder::sanitizeColor(opts.textColor, QStringLiteral("white"));
    const QString accent = MagickCommandBuilder::sanitizeColor(opts.accentColor, QStringLiteral("#0078D4"));
    const double durationSec = qMax(0.0, opts.videoDurationSec);

    const QString cardPath = Job::workspaceToken() + QStringLiteral("/overlay_card.png");
    const int iconSize = qBound(24, cardH - 32, 128);
    const int textX = safeIcon.isEmpty() ? 28 : (24 + iconSize + 14);

    JobStep cardStep;
    cardStep.program = magick;
    cardStep.engine = JobEngine::ImageMagick;
    cardStep.hasEngineOverride = true;
    cardStep.duration = 0.0;
    cardStep.arguments = {
        QStringLiteral("-size"), QStringLiteral("%1x%2").arg(cardW).arg(cardH),
        QStringLiteral("xc:none"),
        QStringLiteral("-fill"), bg,
        QStringLiteral("-draw"),
        QStringLiteral("roundrectangle 0,0 %1,%2 %3,%3").arg(cardW - 1).arg(cardH - 1).arg(radius),
        QStringLiteral("-fill"), accent,
        QStringLiteral("-draw"),
        QStringLiteral("roundrectangle 8,14 14,%1 3,3").arg(cardH - 14)
    };
    if (!safeIcon.isEmpty()) {
        cardStep.arguments << QStringLiteral("(")
                           << safeIcon
                           << QStringLiteral("-resize") << QStringLiteral("%1x%1").arg(iconSize)
                           << QStringLiteral(")")
                           << QStringLiteral("-gravity") << QStringLiteral("West")
                           << QStringLiteral("-geometry") << QStringLiteral("+24+0")
                           << QStringLiteral("-composite");
    }
    cardStep.arguments << QStringLiteral("-fill") << textCol
                       << QStringLiteral("-pointsize") << QStringLiteral("24")
                       << QStringLiteral("-gravity") << QStringLiteral("NorthWest")
                       << QStringLiteral("-annotate") << QStringLiteral("+%1+18").arg(textX)
                       << safeTitle;
    if (!safeSub.isEmpty()) {
        cardStep.arguments << QStringLiteral("-fill") << QStringLiteral("#D0D0D0")
                           << QStringLiteral("-pointsize") << QStringLiteral("16")
                           << QStringLiteral("-gravity") << QStringLiteral("NorthWest")
                           << QStringLiteral("-annotate") << QStringLiteral("+%1+54").arg(textX)
                           << safeSub;
    }
    cardStep.arguments << (QStringLiteral("PNG32:") + cardPath);

    QString overlayExpr = overlayPositionExpr(opts.position, margin);
    if (opts.endTimeSec > 0.0 && opts.endTimeSec > opts.startTimeSec) {
        const double startSec = qMax(0.0, opts.startTimeSec);
        overlayExpr += QStringLiteral(":enable='between(t,%1,%2)'")
                           .arg(startSec, 0, 'f', 3)
                           .arg(opts.endTimeSec, 0, 'f', 3);
    }

    JobStep compositeStep;
    compositeStep.program = ffmpeg;
    compositeStep.engine = JobEngine::FFmpeg;
    compositeStep.hasEngineOverride = true;
    compositeStep.duration = durationSec;
    compositeStep.arguments = {
        QStringLiteral("-y"),
        QStringLiteral("-i"), inputPath,
        QStringLiteral("-i"), cardPath,
        QStringLiteral("-filter_complex"),
        QStringLiteral("[0:v][1:v]overlay=%1[vout]").arg(overlayExpr),
        QStringLiteral("-map"), QStringLiteral("[vout]"),
        QStringLiteral("-map"), QStringLiteral("0:a?"),
        QStringLiteral("-c:v"), QStringLiteral("libx264"),
        QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
        QStringLiteral("-crf"), QString::number(crf),
        QStringLiteral("-c:a"), QStringLiteral("copy"),
        outputPath
    };

    SynergyJobPlan plan;
    plan.valid = true;
    plan.steps = {cardStep, compositeStep};
    plan.outputPath = outputPath;
    plan.totalDuration = durationSec;
    return plan;
}

SynergyJobPlan MediaSynergyBuilder::buildOptimizedAnimation(const QString &ffmpegPath,
                                                            const QString &magickPath,
                                                            const OptimizedAnimOptions &opts)
{
    const QString ffmpeg = validateToolPath(ffmpegPath);
    const QString magick = validateToolPath(magickPath);
    if (ffmpeg.isEmpty()) {
        return invalidPlan(QStringLiteral("FFmpeg path is empty"));
    }
    if (magick.isEmpty()) {
        return invalidPlan(QStringLiteral("ImageMagick path is empty"));
    }

    const QString inputPath = MagickCommandBuilder::sanitizeInputPath(opts.inputVideoPath);
    const QString outputPath = MagickCommandBuilder::sanitizeInputPath(opts.outputPath);
    if (inputPath.isEmpty()) {
        return invalidPlan(QStringLiteral("Invalid input video path"));
    }
    if (outputPath.isEmpty()) {
        return invalidPlan(QStringLiteral("Invalid output animation path"));
    }

    const QString format = opts.format.trimmed().toLower();
    if (format != QLatin1String("gif") && format != QLatin1String("webp")) {
        return invalidPlan(QStringLiteral("Unsupported animation format: %1").arg(opts.format));
    }

    if (opts.durationSec <= 0.0) {
        return invalidPlan(QStringLiteral("Animation duration must be positive"));
    }

    const double startSec = qMax(0.0, opts.startSec);
    const double durationSec = qMax(0.1, opts.durationSec);
    const int fps = qBound(1, opts.fps, 60);
    const int width = qBound(64, opts.width, 3840);
    const int loopCount = qMax(0, opts.loopCount);
    const int maxColors = qBound(16, opts.maxColors, 256);
    const int fuzzPercent = qBound(0, opts.fuzzPercent, 15);
    const int quality = qBound(1, opts.quality, 100);
    const int saturation = qBound(0, opts.saturation, 200);
    const int delayCentisec = qMax(1, qRound(100.0 / fps));

    const QString ws = Job::workspaceToken();
    const QString framePattern = ws + QStringLiteral("/frame_%04d.png");
    const QString frameGlob = ws + QStringLiteral("/frame_*.png");

    JobStep extractStep;
    extractStep.program = ffmpeg;
    extractStep.engine = JobEngine::FFmpeg;
    extractStep.hasEngineOverride = true;
    extractStep.duration = durationSec;
    extractStep.arguments << QStringLiteral("-y");
    if (startSec > 0.0) {
        extractStep.arguments << QStringLiteral("-ss") << QString::number(startSec, 'f', 3);
    }
    extractStep.arguments << QStringLiteral("-t") << QString::number(durationSec, 'f', 3)
                          << QStringLiteral("-i") << inputPath
                          << QStringLiteral("-vf")
                          << QStringLiteral("fps=%1,scale=%2:-2:flags=lanczos").arg(fps).arg(width)
                          << framePattern;

    JobStep encodeStep;
    encodeStep.program = magick;
    encodeStep.engine = JobEngine::ImageMagick;
    encodeStep.hasEngineOverride = true;
    encodeStep.duration = 0.0;
    encodeStep.arguments << QStringLiteral("-delay") << QString::number(delayCentisec)
                         << QStringLiteral("-loop") << QString::number(loopCount)
                         << frameGlob;

    if (saturation != 100) {
        encodeStep.arguments << QStringLiteral("-modulate")
                             << QStringLiteral("100,%1,100").arg(saturation);
    }
    if (opts.sharpen) {
        encodeStep.arguments << QStringLiteral("-unsharp") << QStringLiteral("0x1.0");
    }
    if (opts.autoTrim) {
        encodeStep.arguments << QStringLiteral("-fuzz") << QStringLiteral("2%")
                             << QStringLiteral("-trim")
                             << QStringLiteral("+repage");
    }

    if (format == QLatin1String("gif")) {
        if (fuzzPercent > 0) {
            encodeStep.arguments << QStringLiteral("-fuzz")
                                 << QStringLiteral("%1%").arg(fuzzPercent);
        }
        encodeStep.arguments << QStringLiteral("-layers") << QStringLiteral("OptimizePlus")
                             << QStringLiteral("-colors") << QString::number(maxColors);
    } else {
        encodeStep.arguments << QStringLiteral("-quality") << QString::number(quality)
                             << QStringLiteral("-define") << QStringLiteral("webp:method=4");
    }
    encodeStep.arguments << outputPath;

    SynergyJobPlan plan;
    plan.valid = true;
    plan.steps = {extractStep, encodeStep};
    plan.outputPath = outputPath;
    plan.totalDuration = durationSec;
    return plan;
}
