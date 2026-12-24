#include "MagickCommandBuilder.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <functional>

namespace {

QString gravityForPosition(const QString &position)
{
    const QString pos = position.trimmed().toLower();
    if (pos == QLatin1String("top-left")) {
        return QStringLiteral("NorthWest");
    }
    if (pos == QLatin1String("top-right")) {
        return QStringLiteral("NorthEast");
    }
    if (pos == QLatin1String("bottom-left")) {
        return QStringLiteral("SouthWest");
    }
    if (pos == QLatin1String("center")) {
        return QStringLiteral("Center");
    }
    return QStringLiteral("SouthEast");
}

QString sanitizeWatermarkText(const QString &text)
{
    QString cleaned;
    cleaned.reserve(text.size() + 4);
    for (const QChar ch : text) {
        if (ch == QChar::Null) {
            continue;
        }
        if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n')) {
            cleaned.append(QLatin1Char(' '));
            continue;
        }
        if (ch == QLatin1Char('%')) {
            // Double '%' so ImageMagick does not expand format escapes.
            cleaned.append(QStringLiteral("%%"));
            continue;
        }
        cleaned.append(ch);
    }
    // Neutralize leading '@' so ImageMagick cannot treat text as a filename.
    if (cleaned.startsWith(QLatin1Char('@'))) {
        cleaned.prepend(QLatin1Char(' '));
    }
    return cleaned;
}

} // namespace

QString MagickCommandBuilder::sanitizeInputPath(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.contains(QChar::Null) ||
        trimmed.contains(QLatin1Char('\r')) ||
        trimmed.contains(QLatin1Char('\n'))) {
        return {};
    }
    // Reject ImageMagick '@file' indirection and option injection ('-flag').
    if (trimmed.startsWith(QLatin1Char('@')) || trimmed.startsWith(QLatin1Char('-'))) {
        return {};
    }

    // Reject coder/protocol prefixes (e.g. https:, mvg:, ephemeral:, label:),
    // while allowing standard Windows drive letters like "C:/..." or "C:\...".
    static const QRegularExpression kProtocolRegex(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*:"));
    static const QRegularExpression kWinDriveRegex(QStringLiteral("^[A-Za-z]:[/\\\\]"));
    if (kProtocolRegex.match(trimmed).hasMatch() && !kWinDriveRegex.match(trimmed).hasMatch()) {
        return {};
    }

    return QDir::cleanPath(QFileInfo(trimmed).absoluteFilePath());
}

QString MagickCommandBuilder::sanitizeColor(const QString &color, const QString &fallback)
{
    static const QRegularExpression kColorRegex(QStringLiteral("^(#[0-9A-Fa-f]{3,8}|[A-Za-z]+)$"));
    const QString trimmed = color.trimmed();
    if (!trimmed.isEmpty() && kColorRegex.match(trimmed).hasMatch()) {
        return trimmed;
    }
    return fallback;
}

QStringList MagickCommandBuilder::buildConvert(const MagickConvertOptions &opts)
{
    const QString inPath = sanitizeInputPath(opts.inputPath);
    const QString outPath = sanitizeInputPath(opts.outputPath);
    if (inPath.isEmpty() || outPath.isEmpty()) {
        return {};
    }

    QStringList args;
    args << QStringLiteral("-monitor") << inPath;

    if (opts.autoOrient) {
        args << QStringLiteral("-auto-orient");
    }

    if (opts.autoTrim) {
        args << QStringLiteral("-fuzz") << QStringLiteral("2%")
             << QStringLiteral("-trim") << QStringLiteral("+repage");
    }

    if (opts.cropW > 0 && opts.cropH > 0) {
        const int cropX = qMax(0, opts.cropX);
        const int cropY = qMax(0, opts.cropY);
        args << QStringLiteral("-crop")
             << QStringLiteral("%1x%2+%3+%4").arg(opts.cropW).arg(opts.cropH).arg(cropX).arg(cropY)
             << QStringLiteral("+repage");
    }

    if (opts.resizeW > 0 || opts.resizeH > 0) {
        args << QStringLiteral("-filter") << QStringLiteral("Lanczos");
        QString geom;
        if (opts.resizeW > 0 && opts.resizeH > 0) {
            geom = QStringLiteral("%1x%2").arg(opts.resizeW).arg(opts.resizeH);
            if (!opts.keepAspect) {
                geom += QLatin1Char('!');
            }
        } else if (opts.resizeW > 0) {
            geom = QStringLiteral("%1x").arg(opts.resizeW);
        } else {
            geom = QStringLiteral("x%1").arg(opts.resizeH);
        }
        args << QStringLiteral("-resize") << geom;
    }

    const int normalizedRot = ((opts.rotateDegrees % 360) + 360) % 360;
    if (normalizedRot != 0) {
        args << QStringLiteral("-rotate") << QString::number(normalizedRot);
    }

    if (opts.flipH) {
        args << QStringLiteral("-flop");
    }
    if (opts.flipV) {
        args << QStringLiteral("-flip");
    }

    QString fmt = opts.outputFormat.trimmed().toLower();
    if (fmt.isEmpty()) {
        fmt = QFileInfo(outPath).suffix().toLower();
    }
    const bool isJpeg = (fmt == QLatin1String("jpg") || fmt == QLatin1String("jpeg"));
    const bool isOpaqueFormat = (isJpeg || fmt == QLatin1String("bmp"));
    if (isOpaqueFormat && !opts.backgroundColor.trimmed().isEmpty()) {
        const QString bg = sanitizeColor(opts.backgroundColor, QStringLiteral("white"));
        args << QStringLiteral("-background") << bg
             << QStringLiteral("-alpha") << QStringLiteral("remove")
             << QStringLiteral("-alpha") << QStringLiteral("off");
    }

    if (opts.stripMetadata) {
        args << QStringLiteral("-strip");
    }

    args << QStringLiteral("-quality") << QString::number(qBound(1, opts.quality, 100));

    if (opts.targetSizeKb > 0 && isJpeg) {
        args << QStringLiteral("-define")
             << QStringLiteral("jpeg:extent=%1kb").arg(opts.targetSizeKb);
    }

    args << outPath;
    return args;
}

QStringList MagickCommandBuilder::buildMultiSizeIco(const MagickIconOptions &opts)
{
    const QString inPath = sanitizeInputPath(opts.inputPath);
    const QString outPath = sanitizeInputPath(opts.outputPath);
    if (inPath.isEmpty() || outPath.isEmpty()) {
        return {};
    }

    QList<int> validSizes;
    for (int s : opts.sizes) {
        if (s >= 16 && s <= 256 && !validSizes.contains(s)) {
            validSizes.append(s);
        }
    }
    if (validSizes.isEmpty()) {
        validSizes = {256, 128, 64, 48, 32, 16};
    }
    std::sort(validSizes.begin(), validSizes.end(), std::greater<int>());

    QStringList sizeStrings;
    sizeStrings.reserve(validSizes.size());
    for (int s : std::as_const(validSizes)) {
        sizeStrings.append(QString::number(s));
    }
    const int canvasSize = validSizes.first();

    QStringList args;
    args << QStringLiteral("-monitor") << inPath
         << QStringLiteral("-auto-orient")
         << QStringLiteral("-background") << QStringLiteral("none");

    if (opts.autoTrim) {
        args << QStringLiteral("-fuzz") << QStringLiteral("2%")
             << QStringLiteral("-trim") << QStringLiteral("+repage");
    }

    args << QStringLiteral("-gravity") << QStringLiteral("center")
         << QStringLiteral("-resize") << QStringLiteral("%1x%1").arg(canvasSize)
         << QStringLiteral("-extent") << QStringLiteral("%1x%1").arg(canvasSize)
         << QStringLiteral("-define")
         << QStringLiteral("icon:auto-resize=%1").arg(sizeStrings.join(QLatin1Char(',')))
         << outPath;
    return args;
}

QStringList MagickCommandBuilder::buildImagesToPdf(const MagickImagesToPdfOptions &opts)
{
    const QString outPath = sanitizeInputPath(opts.outputPath);
    if (outPath.isEmpty()) {
        return {};
    }

    QStringList inputs;
    for (const QString &raw : opts.inputPaths) {
        const QString cleaned = sanitizeInputPath(raw);
        if (!cleaned.isEmpty()) {
            inputs.append(cleaned);
        }
    }
    if (inputs.isEmpty()) {
        return {};
    }

    QStringList args;
    args << QStringLiteral("-monitor");
    args.append(inputs);
    args << QStringLiteral("-auto-orient")
         << QStringLiteral("-density") << QString::number(qBound(36, opts.dpi, 1200))
         << QStringLiteral("-quality") << QString::number(qBound(1, opts.quality, 100))
         << outPath;
    return args;
}

QStringList MagickCommandBuilder::buildPdfToImages(const MagickPdfToImagesOptions &opts)
{
    const QString inPdf = sanitizeInputPath(opts.inputPdfPath);
    const QString outPattern = sanitizeInputPath(opts.outputPattern);
    if (inPdf.isEmpty() || outPattern.isEmpty()) {
        return {};
    }

    QStringList args;
    // -density must precede the input PDF so ImageMagick rasterizes at target DPI.
    args << QStringLiteral("-monitor")
         << QStringLiteral("-density") << QString::number(qBound(36, opts.dpi, 1200))
         << inPdf
         << QStringLiteral("-quality") << QString::number(qBound(1, opts.quality, 100))
         << outPattern;
    return args;
}

QStringList MagickCommandBuilder::buildEffects(const MagickEffectsOptions &opts)
{
    const QString inPath = sanitizeInputPath(opts.inputPath);
    const QString outPath = sanitizeInputPath(opts.outputPath);
    if (inPath.isEmpty() || outPath.isEmpty()) {
        return {};
    }

    QStringList args;
    args << QStringLiteral("-monitor") << inPath << QStringLiteral("-auto-orient");

    if (opts.brightness != 100 || opts.saturation != 100) {
        const int brightness = qBound(0, opts.brightness, 200);
        const int saturation = qBound(0, opts.saturation, 200);
        args << QStringLiteral("-modulate")
             << QStringLiteral("%1,%2,100").arg(brightness).arg(saturation);
    }

    if (opts.grayscale) {
        args << QStringLiteral("-colorspace") << QStringLiteral("Gray");
    }

    if (opts.autoLevel) {
        args << QStringLiteral("-auto-level");
    }

    if (opts.sharpenSigma > 0.0) {
        args << QStringLiteral("-unsharp")
             << QStringLiteral("0x%1").arg(opts.sharpenSigma, 0, 'f', 2);
    }

    if (opts.roundedRadius > 0) {
        const int radius = qBound(1, opts.roundedRadius, 4096);
        args << QStringLiteral("-alpha") << QStringLiteral("set")
             << QStringLiteral("(")
             << QStringLiteral("+clone")
             << QStringLiteral("-alpha") << QStringLiteral("extract")
             << QStringLiteral("-draw")
             << QStringLiteral("fill black polygon 0,0 0,%1 %1,0 fill white circle %1,%1 %1,0").arg(radius)
             << QStringLiteral("(") << QStringLiteral("+clone") << QStringLiteral("-flip") << QStringLiteral(")")
             << QStringLiteral("-compose") << QStringLiteral("Multiply") << QStringLiteral("-composite")
             << QStringLiteral("(") << QStringLiteral("+clone") << QStringLiteral("-flop") << QStringLiteral(")")
             << QStringLiteral("-compose") << QStringLiteral("Multiply") << QStringLiteral("-composite")
             << QStringLiteral(")")
             << QStringLiteral("-alpha") << QStringLiteral("off")
             << QStringLiteral("-compose") << QStringLiteral("CopyOpacity")
             << QStringLiteral("-composite");
    }

    if (opts.borderWidth > 0) {
        const QString borderColor = sanitizeColor(opts.borderColor, QStringLiteral("white"));
        args << QStringLiteral("-bordercolor") << borderColor
             << QStringLiteral("-border") << QString::number(qBound(1, opts.borderWidth, 512));
    }

    const QString gravity = gravityForPosition(opts.watermarkPosition);
    const int opacity = qBound(0, opts.watermarkOpacity, 100);

    if (!opts.watermarkImagePath.trimmed().isEmpty()) {
        const QString wmImg = sanitizeInputPath(opts.watermarkImagePath);
        if (!wmImg.isEmpty()) {
            args << wmImg
                 << QStringLiteral("-gravity") << gravity
                 << QStringLiteral("-geometry") << QStringLiteral("+16+16")
                 << QStringLiteral("-compose") << QStringLiteral("dissolve")
                 << QStringLiteral("-define") << QStringLiteral("compose:args=%1").arg(opacity)
                 << QStringLiteral("-composite");
        }
    }

    if (!opts.watermarkText.isEmpty()) {
        const QString safeText = sanitizeWatermarkText(opts.watermarkText);
        if (!safeText.isEmpty()) {
            const double alpha = opacity / 100.0;
            args << QStringLiteral("-compose") << QStringLiteral("Over")
                 << QStringLiteral("-gravity") << gravity
                 << QStringLiteral("-pointsize") << QStringLiteral("24")
                 << QStringLiteral("-fill")
                 << QStringLiteral("rgba(255,255,255,%1)").arg(alpha, 0, 'f', 2)
                 << QStringLiteral("-annotate") << QStringLiteral("+16+16")
                 << safeText;
        }
    }

    args << QStringLiteral("-quality") << QString::number(qBound(1, opts.quality, 100))
         << outPath;
    return args;
}

QStringList MagickCommandBuilder::buildMontage(const MagickMontageOptions &opts)
{
    const QString outPath = sanitizeInputPath(opts.outputPath);
    if (outPath.isEmpty()) {
        return {};
    }

    QStringList inputs;
    for (const QString &raw : opts.inputPaths) {
        const QString cleaned = sanitizeInputPath(raw);
        if (!cleaned.isEmpty()) {
            inputs.append(cleaned);
        }
    }
    if (inputs.isEmpty()) {
        return {};
    }

    const QString mode = opts.mode.trimmed().toLower();
    QString tile;
    if (mode == QLatin1String("vertical")) {
        tile = QStringLiteral("1x%1").arg(inputs.size());
    } else if (mode == QLatin1String("grid")) {
        tile = QStringLiteral("%1x").arg(qMax(1, opts.columns));
    } else {
        tile = QStringLiteral("%1x1").arg(inputs.size());
    }

    const int spacing = qBound(0, opts.spacing, 256);
    const int padding = qBound(0, opts.padding, 256);
    const QString bg = sanitizeColor(opts.backgroundColor, QStringLiteral("white"));

    QStringList args;
    args << QStringLiteral("montage") << QStringLiteral("-monitor");
    args.append(inputs);
    args << QStringLiteral("-tile") << tile
         << QStringLiteral("-geometry") << QStringLiteral("+%1+%1").arg(spacing)
         << QStringLiteral("-background") << bg;

    if (padding > 0) {
        args << QStringLiteral("-bordercolor") << bg
             << QStringLiteral("-border") << QString::number(padding);
    }

    args << QStringLiteral("-quality") << QString::number(qBound(1, opts.quality, 100))
         << outPath;
    return args;
}
