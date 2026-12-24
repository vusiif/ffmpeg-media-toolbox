#pragma once

#include <QList>
#include <QString>
#include <QStringList>

struct MagickConvertOptions {
    QString inputPath;
    QString outputPath;
    QString outputFormat;      // e.g. "png", "jpg", "webp", "avif", "heic", "tiff", "bmp", "gif"
    int cropX = 0;
    int cropY = 0;
    int cropW = 0;
    int cropH = 0;
    int resizeW = 0;
    int resizeH = 0;
    bool keepAspect = true;
    int rotateDegrees = 0;     // 0, 90, 180, 270
    bool flipH = false;        // -flop
    bool flipV = false;        // -flip
    int quality = 90;          // 1..100
    int targetSizeKb = 0;      // >0 emits -define jpeg:extent=XXXkb (for jpg/jpeg)
    bool stripMetadata = false;// -strip
    bool autoTrim = false;     // -fuzz 2% -trim +repage
    bool autoOrient = true;    // -auto-orient
    QString backgroundColor;   // e.g. "white", "black", "none", "#FFFFFF"
};

struct MagickIconOptions {
    QString inputPath;
    QString outputPath;
    QList<int> sizes = {256, 128, 64, 48, 32, 16};
    bool autoTrim = false;
};

struct MagickImagesToPdfOptions {
    QStringList inputPaths;
    QString outputPath;
    int dpi = 150;
    int quality = 90;
};

struct MagickPdfToImagesOptions {
    QString inputPdfPath;
    QString outputPattern;     // e.g. "C:/out/page_%03d.png"
    int dpi = 150;
    int quality = 92;
};

struct MagickEffectsOptions {
    QString inputPath;
    QString outputPath;
    QString watermarkText;
    QString watermarkImagePath;
    QString watermarkPosition = QStringLiteral("bottom-right"); // top-left, top-right, bottom-left, bottom-right, center
    int watermarkOpacity = 70; // 0..100
    int roundedRadius = 0;     // px, >0 applies rounded alpha corners
    int borderWidth = 0;       // px
    QString borderColor = QStringLiteral("white");
    int brightness = 100;      // 0..200 (100 = unchanged)
    int saturation = 100;      // 0..200 (100 = unchanged)
    double sharpenSigma = 0.0; // >0 emits -unsharp 0x<sigma>
    bool grayscale = false;
    bool autoLevel = false;
    int quality = 92;
};

struct MagickMontageOptions {
    QStringList inputPaths;
    QString outputPath;
    QString mode = QStringLiteral("horizontal"); // horizontal, vertical, grid
    int columns = 2;
    int spacing = 0;
    int padding = 0;
    QString backgroundColor = QStringLiteral("white");
    int quality = 92;
};

class MagickCommandBuilder
{
public:
    static QString sanitizeInputPath(const QString &path);
    static QString sanitizeColor(const QString &color, const QString &fallback = QStringLiteral("white"));

    static QStringList buildConvert(const MagickConvertOptions &opts);
    static QStringList buildMultiSizeIco(const MagickIconOptions &opts);
    static QStringList buildImagesToPdf(const MagickImagesToPdfOptions &opts);
    static QStringList buildPdfToImages(const MagickPdfToImagesOptions &opts);
    static QStringList buildEffects(const MagickEffectsOptions &opts);
    static QStringList buildMontage(const MagickMontageOptions &opts);
};
