#pragma once

#include "jobs/Job.h"

#include <QList>
#include <QMap>
#include <QString>

struct SynergyJobPlan {
    bool valid = false;
    QString error;
    QList<JobStep> steps;
    QMap<QString, QString> workspaceFiles;
    QString outputPath;
    double totalDuration = 0.0;
};

struct ContactSheetOptions {
    QString inputVideoPath;
    QString outputImagePath;
    double videoDurationSec = 0.0;
    int columns = 4;
    int rows = 4;
    int tileWidth = 320;
    int spacing = 8;
    QString backgroundColor = QStringLiteral("#181818");
    QString textColor = QStringLiteral("white");
    QString headerTitle;
    int quality = 92;
};

struct OverlayCardOptions {
    QString inputVideoPath;
    QString outputVideoPath;
    double videoDurationSec = 0.0;
    QString titleText;
    QString subtitleText;
    QString iconImagePath;
    QString position = QStringLiteral("bottom-left"); // top-left, top-right, bottom-left, bottom-right, center
    int margin = 24;
    QString cardBgColor = QStringLiteral("#000000B0");
    QString textColor = QStringLiteral("white");
    QString accentColor = QStringLiteral("#0078D4");
    int cardWidth = 420;
    int cardHeight = 96;
    int cornerRadius = 16;
    double startTimeSec = 0.0;
    double endTimeSec = 0.0; // <= 0 or <= startTimeSec means full duration
    int crf = 20;
};

struct OptimizedAnimOptions {
    QString inputVideoPath;
    QString outputPath;
    double startSec = 0.0;
    double durationSec = 5.0;
    int fps = 12;
    int width = 480;
    QString format = QStringLiteral("gif"); // "gif" or "webp"
    int loopCount = 0;                      // 0 = infinite, >=1 = exact loops
    int maxColors = 128;                    // 16..256 (GIF)
    int fuzzPercent = 2;                    // 0..15 (GIF)
    int quality = 85;                       // 1..100 (WebP)
    bool autoTrim = false;
    bool sharpen = false;
    int saturation = 100;                   // 0..200
};

class MediaSynergyBuilder
{
public:
    static QString sanitizeDrawText(const QString &text);

    static SynergyJobPlan buildContactSheet(const QString &ffmpegPath,
                                            const QString &magickPath,
                                            const ContactSheetOptions &opts);

    static SynergyJobPlan buildOverlayCardVideo(const QString &ffmpegPath,
                                                const QString &magickPath,
                                                const OverlayCardOptions &opts);

    static SynergyJobPlan buildOptimizedAnimation(const QString &ffmpegPath,
                                                  const QString &magickPath,
                                                  const OptimizedAnimOptions &opts);
};
