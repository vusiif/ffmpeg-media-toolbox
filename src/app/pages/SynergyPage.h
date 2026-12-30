#pragma once

#include <QFutureWatcher>
#include <QPointer>
#include <QString>
#include <QWidget>

#include "media/MediaFile.h"

class FFmpegLocator;
class MagickLocator;
class MediaProbeService;
class JobQueue;
enum class JobType;
struct SynergyJobPlan;

class QStackedWidget;
class ElaCheckBox;
class ElaComboBox;
class ElaDoubleSpinBox;
class ElaLineEdit;
class ElaPivot;
class ElaPushButton;
class ElaSpinBox;
class ElaText;

class SynergyPage : public QWidget
{
    Q_OBJECT

public:
    explicit SynergyPage(FFmpegLocator *ffmpegLocator,
                         MagickLocator *magickLocator,
                         MediaProbeService *probeService,
                         JobQueue *queue,
                         QWidget *parent = nullptr);
    ~SynergyPage() override;

    void retranslateUi();

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    enum TabIndex {
        TabContactSheet = 0,
        TabOverlayCard = 1,
        TabOptimizedAnim = 2,
        TabCount = 3
    };

    QWidget *buildContactSheetTab();
    QWidget *buildOverlayCardTab();
    QWidget *buildOptimizedAnimTab();

    void updateEngineStatus();
    bool ensureEnginesReady();
    bool ensureVideoSelected(int tabIndex);
    void browseVideoForTab(int tabIndex);
    void loadVideoForTab(int tabIndex, const QString &path);
    void browseCardIcon();
    void startProbe(int tabIndex, const QString &path);
    void updateDurationLabel(int tabIndex);
    void enqueuePlan(const SynergyJobPlan &plan,
                     JobType type,
                     const QStringList &inputs,
                     const QString &jobName);

    void generateContactSheet();
    void generateOverlayCard();
    void generateOptimizedAnim();

    FFmpegLocator *m_ffmpegLocator = nullptr;
    MagickLocator *m_magickLocator = nullptr;
    MediaProbeService *m_probeService = nullptr;
    JobQueue *m_queue = nullptr;

    bool m_isDragHover = false;

    // Header & navigation
    ElaText *m_titleLabel = nullptr;
    ElaText *m_statusPill = nullptr;
    ElaPivot *m_pivot = nullptr;
    QStackedWidget *m_stackedWidget = nullptr;

    QString m_csTabTitle;
    QString m_cardTabTitle;
    QString m_animTabTitle;

    // Shared per-tab video input & async probe state
    QString m_videoPaths[TabCount];
    double m_durations[TabCount] = {0.0, 0.0, 0.0};
    quint64 m_probeGen[TabCount] = {0, 0, 0};
    QPointer<QFutureWatcher<MediaFile>> m_probeWatchers[TabCount];
    ElaText *m_inputCaptions[TabCount] = {};
    ElaLineEdit *m_inputEdits[TabCount] = {};
    ElaPushButton *m_browseButtons[TabCount] = {};
    ElaText *m_durationLabels[TabCount] = {};

    // Tab 1: Contact Sheet
    ElaText *m_csDescLabel = nullptr;
    ElaText *m_csGridCaption = nullptr;
    ElaSpinBox *m_csColsSpin = nullptr;
    ElaSpinBox *m_csRowsSpin = nullptr;
    ElaText *m_csTileWidthCaption = nullptr;
    ElaSpinBox *m_csTileWidthSpin = nullptr;
    ElaText *m_csSpacingCaption = nullptr;
    ElaSpinBox *m_csSpacingSpin = nullptr;
    ElaText *m_csBgColorCaption = nullptr;
    ElaComboBox *m_csBgColorCombo = nullptr;
    ElaText *m_csHeaderTitleCaption = nullptr;
    ElaLineEdit *m_csHeaderTitleEdit = nullptr;
    ElaText *m_csFormatCaption = nullptr;
    ElaComboBox *m_csFormatCombo = nullptr;
    ElaText *m_csQualityCaption = nullptr;
    ElaSpinBox *m_csQualitySpin = nullptr;
    ElaPushButton *m_csGenerateButton = nullptr;

    // Tab 2: Styled Overlay Card
    ElaText *m_cardDescLabel = nullptr;
    ElaText *m_cardTitleCaption = nullptr;
    ElaLineEdit *m_cardTitleEdit = nullptr;
    ElaText *m_cardSubtitleCaption = nullptr;
    ElaLineEdit *m_cardSubtitleEdit = nullptr;
    ElaText *m_cardIconCaption = nullptr;
    ElaLineEdit *m_cardIconEdit = nullptr;
    ElaPushButton *m_cardIconBrowseButton = nullptr;
    ElaPushButton *m_cardIconClearButton = nullptr;
    ElaText *m_cardPositionCaption = nullptr;
    ElaComboBox *m_cardPositionCombo = nullptr;
    ElaText *m_cardMarginCaption = nullptr;
    ElaSpinBox *m_cardMarginSpin = nullptr;
    ElaText *m_cardSizeCaption = nullptr;
    ElaSpinBox *m_cardWidthSpin = nullptr;
    ElaSpinBox *m_cardHeightSpin = nullptr;
    ElaText *m_cardRadiusCaption = nullptr;
    ElaSpinBox *m_cardRadiusSpin = nullptr;
    ElaText *m_cardColorsCaption = nullptr;
    ElaComboBox *m_cardBgColorCombo = nullptr;
    ElaComboBox *m_cardTextColorCombo = nullptr;
    ElaComboBox *m_cardAccentColorCombo = nullptr;
    ElaText *m_cardTimeRangeCaption = nullptr;
    ElaDoubleSpinBox *m_cardStartSpin = nullptr;
    ElaDoubleSpinBox *m_cardEndSpin = nullptr;
    ElaText *m_cardCrfCaption = nullptr;
    ElaSpinBox *m_cardCrfSpin = nullptr;
    ElaPushButton *m_cardGenerateButton = nullptr;

    // Tab 3: Optimized Animation
    ElaText *m_animDescLabel = nullptr;
    ElaText *m_animTimeRangeCaption = nullptr;
    ElaDoubleSpinBox *m_animStartSpin = nullptr;
    ElaDoubleSpinBox *m_animDurationSpin = nullptr;
    ElaText *m_animFpsWidthCaption = nullptr;
    ElaSpinBox *m_animFpsSpin = nullptr;
    ElaSpinBox *m_animWidthSpin = nullptr;
    ElaText *m_animFormatCaption = nullptr;
    ElaComboBox *m_animFormatCombo = nullptr;
    ElaText *m_animMaxColorsCaption = nullptr;
    ElaSpinBox *m_animMaxColorsSpin = nullptr;
    ElaText *m_animFuzzCaption = nullptr;
    ElaSpinBox *m_animFuzzSpin = nullptr;
    ElaText *m_animQualityCaption = nullptr;
    ElaSpinBox *m_animQualitySpin = nullptr;
    ElaText *m_animLoopCaption = nullptr;
    ElaSpinBox *m_animLoopSpin = nullptr;
    ElaText *m_animPostFxCaption = nullptr;
    ElaCheckBox *m_animAutoTrimCheck = nullptr;
    ElaCheckBox *m_animSharpenCheck = nullptr;
    ElaText *m_animSaturationCaption = nullptr;
    ElaSpinBox *m_animSaturationSpin = nullptr;
    ElaPushButton *m_animGenerateButton = nullptr;
};
