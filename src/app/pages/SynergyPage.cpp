#include "SynergyPage.h"

#include <QtConcurrent/QtConcurrentRun>

#include <QColor>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QMimeData>
#include <QPainter>
#include <QPen>
#include <QProcess>
#include <QStackedWidget>
#include <QStyle>
#include <QStyleOption>
#include <QUrl>
#include <QVBoxLayout>

#include "ElaCheckBox.h"
#include "ElaComboBox.h"
#include "ElaDoubleSpinBox.h"
#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaPivot.h"
#include "ElaPushButton.h"
#include "ElaScrollArea.h"
#include "ElaScrollPageArea.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "ffmpeg/FFmpegLocator.h"
#include "i18n/TrId.h"
#include "jobs/Job.h"
#include "jobs/JobQueue.h"
#include "magick/MagickLocator.h"
#include "media/MediaProbeService.h"
#include "output/OutputNaming.h"
#include "synergy/MediaSynergyBuilder.h"

namespace {
QString videoFileFilter()
{
    return QStringLiteral(
        "Video files (*.mp4 *.mkv *.mov *.webm *.avi *.flv *.wmv *.m4v *.ts);;All files (*)");
}

QString imageFileFilter()
{
    return QStringLiteral(
        "Image files (*.png *.jpg *.jpeg *.webp *.bmp *.svg *.ico);;All files (*)");
}

QString formatDurationText(double seconds)
{
    if (seconds <= 0.0) {
        return QStringLiteral("--:--");
    }
    const qint64 totalSec = static_cast<qint64>(seconds + 0.5);
    const qint64 hrs = totalSec / 3600;
    const qint64 mins = (totalSec % 3600) / 60;
    const qint64 secs = totalSec % 60;
    if (hrs > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hrs)
            .arg(mins, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}

ElaScrollPageArea *makeCard(QWidget *parent)
{
    auto *card = new ElaScrollPageArea(parent);
    card->setMinimumHeight(0);
    card->setMaximumHeight(QWIDGETSIZE_MAX);
    return card;
}

ElaScrollArea *makeScrollTab(QWidget *parent, QWidget **outContainer, QVBoxLayout **outLayout)
{
    auto *scroll = new ElaScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *container = new QWidget(scroll);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 8, 8, 12);
    layout->setSpacing(14);
    scroll->setWidget(container);

    *outContainer = container;
    *outLayout = layout;
    return scroll;
}

MediaFile runFfprobeSnapshot(const QString &ffprobePath, const QString &filePath)
{
    if (ffprobePath.isEmpty() || !QFileInfo::exists(filePath)) {
        return {};
    }
    QProcess proc;
    proc.start(ffprobePath, {
        QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-of"), QStringLiteral("json"),
        QStringLiteral("-show_format"),
        QStringLiteral("-show_streams"),
        QStringLiteral("-show_chapters"),
        filePath
    });
    if (!proc.waitForFinished(30000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return {};
    }
    if (proc.exitCode() != 0) {
        return {};
    }
    return MediaProbeService::parseProbeJson(QString::fromUtf8(proc.readAllStandardOutput()), filePath);
}
} // namespace

SynergyPage::SynergyPage(FFmpegLocator *ffmpegLocator,
                         MagickLocator *magickLocator,
                         MediaProbeService *probeService,
                         JobQueue *queue,
                         QWidget *parent)
    : QWidget(parent)
    , m_ffmpegLocator(ffmpegLocator)
    , m_magickLocator(magickLocator)
    , m_probeService(probeService)
    , m_queue(queue)
{
    setAcceptDrops(true);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(30, 24, 30, 24);
    root->setSpacing(14);

    // Header Row: Title + Dual-Engine Readiness Status Pill
    auto *headerRow = new QHBoxLayout();
    headerRow->setSpacing(12);

    m_titleLabel = new ElaText(QString(), 13, this);
    m_titleLabel->setTextPixelSize(28);
    headerRow->addWidget(m_titleLabel);
    headerRow->addStretch();

    m_statusPill = new ElaText(QString(), 12, this);
    m_statusPill->setAlignment(Qt::AlignCenter);
    headerRow->addWidget(m_statusPill);
    root->addLayout(headerRow);

    // Segmented Navigation Switcher
    m_pivot = new ElaPivot(this);
    m_pivot->setPivotSpacing(16);
    m_pivot->setMarkWidth(100);
    root->addWidget(m_pivot);

    m_stackedWidget = new QStackedWidget(this);
    connect(m_pivot, &ElaPivot::pivotClicked, m_stackedWidget, &QStackedWidget::setCurrentIndex);
    root->addWidget(m_stackedWidget, 1);

    m_stackedWidget->addWidget(buildContactSheetTab());
    m_stackedWidget->addWidget(buildOverlayCardTab());
    m_stackedWidget->addWidget(buildOptimizedAnimTab());

    if (m_ffmpegLocator) {
        connect(m_ffmpegLocator, &FFmpegLocator::pathsChanged,
                this, &SynergyPage::updateEngineStatus);
    }
    if (m_magickLocator) {
        connect(m_magickLocator, &MagickLocator::pathsChanged,
                this, &SynergyPage::updateEngineStatus);
        connect(m_magickLocator, &MagickLocator::detectionFinished,
                this, [this](bool) { updateEngineStatus(); });
    }

    retranslateUi();
}

SynergyPage::~SynergyPage()
{
    for (int i = 0; i < TabCount; ++i) {
        ++m_probeGen[i];
        if (m_probeWatchers[i]) {
            disconnect(m_probeWatchers[i], nullptr, this, nullptr);
            m_probeWatchers[i]->cancel();
        }
    }
}

QWidget *SynergyPage::buildContactSheetTab()
{
    QWidget *container = nullptr;
    QVBoxLayout *body = nullptr;
    ElaScrollArea *scroll = makeScrollTab(this, &container, &body);

    auto *card = makeCard(container);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 16, 18, 16);
    cardLayout->setSpacing(12);

    m_csDescLabel = new ElaText(QString(), 13, card);
    m_csDescLabel->setWordWrap(true);
    m_csDescLabel->setStyleSheet(QStringLiteral("color: #888888;"));
    cardLayout->addWidget(m_csDescLabel);

    auto *form = new QFormLayout();
    form->setSpacing(10);

    // Input video picker
    m_inputCaptions[TabContactSheet] = new ElaText(QString(), 13, card);
    auto *inputRow = new QHBoxLayout();
    m_inputEdits[TabContactSheet] = new ElaLineEdit(card);
    m_inputEdits[TabContactSheet]->setReadOnly(true);
    m_browseButtons[TabContactSheet] = new ElaPushButton(card);
    connect(m_browseButtons[TabContactSheet], &ElaPushButton::clicked,
            this, [this]() { browseVideoForTab(TabContactSheet); });
    m_durationLabels[TabContactSheet] = new ElaText(QString(), 12, card);
    m_durationLabels[TabContactSheet]->setStyleSheet(QStringLiteral("color: #888888;"));
    inputRow->addWidget(m_inputEdits[TabContactSheet], 1);
    inputRow->addWidget(m_durationLabels[TabContactSheet]);
    inputRow->addWidget(m_browseButtons[TabContactSheet]);
    form->addRow(m_inputCaptions[TabContactSheet], inputRow);

    // Grid: Columns x Rows
    m_csGridCaption = new ElaText(QString(), 13, card);
    auto *gridRow = new QHBoxLayout();
    m_csColsSpin = new ElaSpinBox(card);
    m_csColsSpin->setRange(2, 8);
    m_csColsSpin->setValue(4);
    auto *crossLabel = new ElaText(QStringLiteral("×"), 13, card);
    m_csRowsSpin = new ElaSpinBox(card);
    m_csRowsSpin->setRange(2, 8);
    m_csRowsSpin->setValue(4);
    gridRow->addWidget(m_csColsSpin);
    gridRow->addWidget(crossLabel);
    gridRow->addWidget(m_csRowsSpin);
    gridRow->addStretch();
    form->addRow(m_csGridCaption, gridRow);

    // Tile Width
    m_csTileWidthCaption = new ElaText(QString(), 13, card);
    m_csTileWidthSpin = new ElaSpinBox(card);
    m_csTileWidthSpin->setRange(160, 640);
    m_csTileWidthSpin->setSingleStep(16);
    m_csTileWidthSpin->setValue(320);
    m_csTileWidthSpin->setSuffix(QStringLiteral(" px"));
    form->addRow(m_csTileWidthCaption, m_csTileWidthSpin);

    // Spacing
    m_csSpacingCaption = new ElaText(QString(), 13, card);
    m_csSpacingSpin = new ElaSpinBox(card);
    m_csSpacingSpin->setRange(0, 32);
    m_csSpacingSpin->setValue(8);
    m_csSpacingSpin->setSuffix(QStringLiteral(" px"));
    form->addRow(m_csSpacingCaption, m_csSpacingSpin);

    // Background color
    m_csBgColorCaption = new ElaText(QString(), 13, card);
    m_csBgColorCombo = new ElaComboBox(card);
    m_csBgColorCombo->addItems({
        QStringLiteral("#181818"),
        QStringLiteral("white"),
        QStringLiteral("black"),
        QStringLiteral("#202020")
    });
    form->addRow(m_csBgColorCaption, m_csBgColorCombo);

    // Optional Header Title
    m_csHeaderTitleCaption = new ElaText(QString(), 13, card);
    m_csHeaderTitleEdit = new ElaLineEdit(card);
    form->addRow(m_csHeaderTitleCaption, m_csHeaderTitleEdit);

    // Format
    m_csFormatCaption = new ElaText(QString(), 13, card);
    m_csFormatCombo = new ElaComboBox(card);
    m_csFormatCombo->addItems({
        QStringLiteral("png"),
        QStringLiteral("jpg"),
        QStringLiteral("webp")
    });
    form->addRow(m_csFormatCaption, m_csFormatCombo);

    // Quality
    m_csQualityCaption = new ElaText(QString(), 13, card);
    m_csQualitySpin = new ElaSpinBox(card);
    m_csQualitySpin->setRange(1, 100);
    m_csQualitySpin->setValue(92);
    form->addRow(m_csQualityCaption, m_csQualitySpin);

    cardLayout->addLayout(form);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    m_csGenerateButton = new ElaPushButton(card);
    m_csGenerateButton->setFixedHeight(36);
    m_csGenerateButton->setMinimumWidth(180);
    connect(m_csGenerateButton, &ElaPushButton::clicked,
            this, &SynergyPage::generateContactSheet);
    btnRow->addWidget(m_csGenerateButton);
    cardLayout->addLayout(btnRow);

    body->addWidget(card);
    body->addStretch();
    return scroll;
}

QWidget *SynergyPage::buildOverlayCardTab()
{
    QWidget *container = nullptr;
    QVBoxLayout *body = nullptr;
    ElaScrollArea *scroll = makeScrollTab(this, &container, &body);

    auto *card = makeCard(container);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 16, 18, 16);
    cardLayout->setSpacing(12);

    m_cardDescLabel = new ElaText(QString(), 13, card);
    m_cardDescLabel->setWordWrap(true);
    m_cardDescLabel->setStyleSheet(QStringLiteral("color: #888888;"));
    cardLayout->addWidget(m_cardDescLabel);

    auto *form = new QFormLayout();
    form->setSpacing(10);

    // Input video picker
    m_inputCaptions[TabOverlayCard] = new ElaText(QString(), 13, card);
    auto *inputRow = new QHBoxLayout();
    m_inputEdits[TabOverlayCard] = new ElaLineEdit(card);
    m_inputEdits[TabOverlayCard]->setReadOnly(true);
    m_browseButtons[TabOverlayCard] = new ElaPushButton(card);
    connect(m_browseButtons[TabOverlayCard], &ElaPushButton::clicked,
            this, [this]() { browseVideoForTab(TabOverlayCard); });
    m_durationLabels[TabOverlayCard] = new ElaText(QString(), 12, card);
    m_durationLabels[TabOverlayCard]->setStyleSheet(QStringLiteral("color: #888888;"));
    inputRow->addWidget(m_inputEdits[TabOverlayCard], 1);
    inputRow->addWidget(m_durationLabels[TabOverlayCard]);
    inputRow->addWidget(m_browseButtons[TabOverlayCard]);
    form->addRow(m_inputCaptions[TabOverlayCard], inputRow);

    // Title & Subtitle
    m_cardTitleCaption = new ElaText(QString(), 13, card);
    m_cardTitleEdit = new ElaLineEdit(card);
    form->addRow(m_cardTitleCaption, m_cardTitleEdit);

    m_cardSubtitleCaption = new ElaText(QString(), 13, card);
    m_cardSubtitleEdit = new ElaLineEdit(card);
    form->addRow(m_cardSubtitleCaption, m_cardSubtitleEdit);

    // Optional Icon Image
    m_cardIconCaption = new ElaText(QString(), 13, card);
    auto *iconRow = new QHBoxLayout();
    m_cardIconEdit = new ElaLineEdit(card);
    m_cardIconEdit->setReadOnly(true);
    m_cardIconBrowseButton = new ElaPushButton(card);
    connect(m_cardIconBrowseButton, &ElaPushButton::clicked,
            this, &SynergyPage::browseCardIcon);
    m_cardIconClearButton = new ElaPushButton(card);
    connect(m_cardIconClearButton, &ElaPushButton::clicked,
            this, [this]() { m_cardIconEdit->clear(); });
    iconRow->addWidget(m_cardIconEdit, 1);
    iconRow->addWidget(m_cardIconBrowseButton);
    iconRow->addWidget(m_cardIconClearButton);
    form->addRow(m_cardIconCaption, iconRow);

    // Position
    m_cardPositionCaption = new ElaText(QString(), 13, card);
    m_cardPositionCombo = new ElaComboBox(card);
    m_cardPositionCombo->addItem(QString(), QStringLiteral("bottom-left"));
    m_cardPositionCombo->addItem(QString(), QStringLiteral("bottom-right"));
    m_cardPositionCombo->addItem(QString(), QStringLiteral("top-left"));
    m_cardPositionCombo->addItem(QString(), QStringLiteral("top-right"));
    m_cardPositionCombo->addItem(QString(), QStringLiteral("center"));
    form->addRow(m_cardPositionCaption, m_cardPositionCombo);

    // Margin
    m_cardMarginCaption = new ElaText(QString(), 13, card);
    m_cardMarginSpin = new ElaSpinBox(card);
    m_cardMarginSpin->setRange(0, 200);
    m_cardMarginSpin->setValue(24);
    m_cardMarginSpin->setSuffix(QStringLiteral(" px"));
    form->addRow(m_cardMarginCaption, m_cardMarginSpin);

    // Size: Width x Height
    m_cardSizeCaption = new ElaText(QString(), 13, card);
    auto *sizeRow = new QHBoxLayout();
    m_cardWidthSpin = new ElaSpinBox(card);
    m_cardWidthSpin->setRange(200, 1200);
    m_cardWidthSpin->setSingleStep(10);
    m_cardWidthSpin->setValue(420);
    m_cardWidthSpin->setSuffix(QStringLiteral(" px"));
    auto *sizeCross = new ElaText(QStringLiteral("×"), 13, card);
    m_cardHeightSpin = new ElaSpinBox(card);
    m_cardHeightSpin->setRange(48, 300);
    m_cardHeightSpin->setSingleStep(4);
    m_cardHeightSpin->setValue(96);
    m_cardHeightSpin->setSuffix(QStringLiteral(" px"));
    sizeRow->addWidget(m_cardWidthSpin);
    sizeRow->addWidget(sizeCross);
    sizeRow->addWidget(m_cardHeightSpin);
    sizeRow->addStretch();
    form->addRow(m_cardSizeCaption, sizeRow);

    // Corner Radius
    m_cardRadiusCaption = new ElaText(QString(), 13, card);
    m_cardRadiusSpin = new ElaSpinBox(card);
    m_cardRadiusSpin->setRange(0, 60);
    m_cardRadiusSpin->setValue(16);
    m_cardRadiusSpin->setSuffix(QStringLiteral(" px"));
    form->addRow(m_cardRadiusCaption, m_cardRadiusSpin);

    // Colors: Background / Text / Accent
    m_cardColorsCaption = new ElaText(QString(), 13, card);
    auto *colorsRow = new QHBoxLayout();
    m_cardBgColorCombo = new ElaComboBox(card);
    m_cardBgColorCombo->addItems({
        QStringLiteral("#000000B0"),
        QStringLiteral("#181818CC"),
        QStringLiteral("#102038D0"),
        QStringLiteral("#FFFFFFD8"),
        QStringLiteral("#2B2B2BE0")
    });
    m_cardTextColorCombo = new ElaComboBox(card);
    m_cardTextColorCombo->addItems({
        QStringLiteral("white"),
        QStringLiteral("#F0F0F0"),
        QStringLiteral("#FFD54F"),
        QStringLiteral("black"),
        QStringLiteral("#181818")
    });
    m_cardAccentColorCombo = new ElaComboBox(card);
    m_cardAccentColorCombo->addItems({
        QStringLiteral("#0078D4"),
        QStringLiteral("#10B981"),
        QStringLiteral("#F59E0B"),
        QStringLiteral("#EF4444"),
        QStringLiteral("#8B5CF6"),
        QStringLiteral("#EC4899")
    });
    colorsRow->addWidget(m_cardBgColorCombo);
    colorsRow->addWidget(m_cardTextColorCombo);
    colorsRow->addWidget(m_cardAccentColorCombo);
    colorsRow->addStretch();
    form->addRow(m_cardColorsCaption, colorsRow);

    // Optional Time Window (Start / End, 0 = full video)
    m_cardTimeRangeCaption = new ElaText(QString(), 13, card);
    auto *timeRow = new QHBoxLayout();
    m_cardStartSpin = new ElaDoubleSpinBox(card);
    m_cardStartSpin->setRange(0.0, 86400.0);
    m_cardStartSpin->setDecimals(1);
    m_cardStartSpin->setSingleStep(0.5);
    m_cardStartSpin->setSuffix(QStringLiteral(" s"));
    auto *dashLabel = new ElaText(QStringLiteral("—"), 13, card);
    m_cardEndSpin = new ElaDoubleSpinBox(card);
    m_cardEndSpin->setRange(0.0, 86400.0);
    m_cardEndSpin->setDecimals(1);
    m_cardEndSpin->setSingleStep(0.5);
    m_cardEndSpin->setSuffix(QStringLiteral(" s"));
    timeRow->addWidget(m_cardStartSpin);
    timeRow->addWidget(dashLabel);
    timeRow->addWidget(m_cardEndSpin);
    timeRow->addStretch();
    form->addRow(m_cardTimeRangeCaption, timeRow);

    // CRF
    m_cardCrfCaption = new ElaText(QString(), 13, card);
    m_cardCrfSpin = new ElaSpinBox(card);
    m_cardCrfSpin->setRange(0, 51);
    m_cardCrfSpin->setValue(20);
    form->addRow(m_cardCrfCaption, m_cardCrfSpin);

    cardLayout->addLayout(form);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    m_cardGenerateButton = new ElaPushButton(card);
    m_cardGenerateButton->setFixedHeight(36);
    m_cardGenerateButton->setMinimumWidth(180);
    connect(m_cardGenerateButton, &ElaPushButton::clicked,
            this, &SynergyPage::generateOverlayCard);
    btnRow->addWidget(m_cardGenerateButton);
    cardLayout->addLayout(btnRow);

    body->addWidget(card);
    body->addStretch();
    return scroll;
}

QWidget *SynergyPage::buildOptimizedAnimTab()
{
    QWidget *container = nullptr;
    QVBoxLayout *body = nullptr;
    ElaScrollArea *scroll = makeScrollTab(this, &container, &body);

    auto *card = makeCard(container);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 16, 18, 16);
    cardLayout->setSpacing(12);

    m_animDescLabel = new ElaText(QString(), 13, card);
    m_animDescLabel->setWordWrap(true);
    m_animDescLabel->setStyleSheet(QStringLiteral("color: #888888;"));
    cardLayout->addWidget(m_animDescLabel);

    auto *form = new QFormLayout();
    form->setSpacing(10);

    // Input video picker
    m_inputCaptions[TabOptimizedAnim] = new ElaText(QString(), 13, card);
    auto *inputRow = new QHBoxLayout();
    m_inputEdits[TabOptimizedAnim] = new ElaLineEdit(card);
    m_inputEdits[TabOptimizedAnim]->setReadOnly(true);
    m_browseButtons[TabOptimizedAnim] = new ElaPushButton(card);
    connect(m_browseButtons[TabOptimizedAnim], &ElaPushButton::clicked,
            this, [this]() { browseVideoForTab(TabOptimizedAnim); });
    m_durationLabels[TabOptimizedAnim] = new ElaText(QString(), 12, card);
    m_durationLabels[TabOptimizedAnim]->setStyleSheet(QStringLiteral("color: #888888;"));
    inputRow->addWidget(m_inputEdits[TabOptimizedAnim], 1);
    inputRow->addWidget(m_durationLabels[TabOptimizedAnim]);
    inputRow->addWidget(m_browseButtons[TabOptimizedAnim]);
    form->addRow(m_inputCaptions[TabOptimizedAnim], inputRow);

    // Start Time / Duration
    m_animTimeRangeCaption = new ElaText(QString(), 13, card);
    auto *timeRow = new QHBoxLayout();
    m_animStartSpin = new ElaDoubleSpinBox(card);
    m_animStartSpin->setRange(0.0, 86400.0);
    m_animStartSpin->setDecimals(1);
    m_animStartSpin->setSingleStep(0.5);
    m_animStartSpin->setValue(0.0);
    m_animStartSpin->setSuffix(QStringLiteral(" s"));
    auto *plusLabel = new ElaText(QStringLiteral("+"), 13, card);
    m_animDurationSpin = new ElaDoubleSpinBox(card);
    m_animDurationSpin->setRange(0.5, 300.0);
    m_animDurationSpin->setDecimals(1);
    m_animDurationSpin->setSingleStep(0.5);
    m_animDurationSpin->setValue(5.0);
    m_animDurationSpin->setSuffix(QStringLiteral(" s"));
    timeRow->addWidget(m_animStartSpin);
    timeRow->addWidget(plusLabel);
    timeRow->addWidget(m_animDurationSpin);
    timeRow->addStretch();
    form->addRow(m_animTimeRangeCaption, timeRow);

    // FPS / Width
    m_animFpsWidthCaption = new ElaText(QString(), 13, card);
    auto *fpsWidthRow = new QHBoxLayout();
    m_animFpsSpin = new ElaSpinBox(card);
    m_animFpsSpin->setRange(1, 30);
    m_animFpsSpin->setValue(12);
    m_animFpsSpin->setSuffix(QStringLiteral(" fps"));
    m_animWidthSpin = new ElaSpinBox(card);
    m_animWidthSpin->setRange(120, 1920);
    m_animWidthSpin->setSingleStep(16);
    m_animWidthSpin->setValue(480);
    m_animWidthSpin->setSuffix(QStringLiteral(" px"));
    fpsWidthRow->addWidget(m_animFpsSpin);
    fpsWidthRow->addWidget(m_animWidthSpin);
    fpsWidthRow->addStretch();
    form->addRow(m_animFpsWidthCaption, fpsWidthRow);

    // Format (gif / webp)
    m_animFormatCaption = new ElaText(QString(), 13, card);
    m_animFormatCombo = new ElaComboBox(card);
    m_animFormatCombo->addItems({
        QStringLiteral("gif"),
        QStringLiteral("webp")
    });
    form->addRow(m_animFormatCaption, m_animFormatCombo);

    // Max Colors
    m_animMaxColorsCaption = new ElaText(QString(), 13, card);
    m_animMaxColorsSpin = new ElaSpinBox(card);
    m_animMaxColorsSpin->setRange(16, 256);
    m_animMaxColorsSpin->setValue(128);
    form->addRow(m_animMaxColorsCaption, m_animMaxColorsSpin);

    // Fuzz %
    m_animFuzzCaption = new ElaText(QString(), 13, card);
    m_animFuzzSpin = new ElaSpinBox(card);
    m_animFuzzSpin->setRange(0, 15);
    m_animFuzzSpin->setValue(2);
    m_animFuzzSpin->setSuffix(QStringLiteral(" %"));
    form->addRow(m_animFuzzCaption, m_animFuzzSpin);

    // Quality
    m_animQualityCaption = new ElaText(QString(), 13, card);
    m_animQualitySpin = new ElaSpinBox(card);
    m_animQualitySpin->setRange(1, 100);
    m_animQualitySpin->setValue(85);
    form->addRow(m_animQualityCaption, m_animQualitySpin);

    // Loop Count
    m_animLoopCaption = new ElaText(QString(), 13, card);
    m_animLoopSpin = new ElaSpinBox(card);
    m_animLoopSpin->setRange(0, 100);
    m_animLoopSpin->setValue(0);
    form->addRow(m_animLoopCaption, m_animLoopSpin);

    // Post-FX
    m_animPostFxCaption = new ElaText(QString(), 13, card);
    auto *fxRow = new QHBoxLayout();
    m_animAutoTrimCheck = new ElaCheckBox(card);
    m_animSharpenCheck = new ElaCheckBox(card);
    fxRow->addWidget(m_animAutoTrimCheck);
    fxRow->addWidget(m_animSharpenCheck);
    fxRow->addStretch();
    form->addRow(m_animPostFxCaption, fxRow);

    // Saturation
    m_animSaturationCaption = new ElaText(QString(), 13, card);
    m_animSaturationSpin = new ElaSpinBox(card);
    m_animSaturationSpin->setRange(0, 200);
    m_animSaturationSpin->setValue(100);
    m_animSaturationSpin->setSuffix(QStringLiteral(" %"));
    form->addRow(m_animSaturationCaption, m_animSaturationSpin);

    cardLayout->addLayout(form);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    m_animGenerateButton = new ElaPushButton(card);
    m_animGenerateButton->setFixedHeight(36);
    m_animGenerateButton->setMinimumWidth(180);
    connect(m_animGenerateButton, &ElaPushButton::clicked,
            this, &SynergyPage::generateOptimizedAnim);
    btnRow->addWidget(m_animGenerateButton);
    cardLayout->addLayout(btnRow);

    body->addWidget(card);
    body->addStretch();
    return scroll;
}

void SynergyPage::updateEngineStatus()
{
    const bool ready = m_ffmpegLocator && m_ffmpegLocator->isValid()
                    && m_magickLocator && m_magickLocator->isValid();
    if (ready) {
        m_statusPill->setText(trId("synergy.status.ready"));
        m_statusPill->setStyleSheet(QStringLiteral(
            "color: #0e7a0d; background: rgba(14, 122, 13, 0.12); border-radius: 10px; padding: 3px 10px;"));
    } else {
        m_statusPill->setText(trId("synergy.status.missing"));
        m_statusPill->setStyleSheet(QStringLiteral(
            "color: #9e6b00; background: rgba(196, 130, 0, 0.14); border-radius: 10px; padding: 3px 10px;"));
    }
}

bool SynergyPage::ensureEnginesReady()
{
    const bool ready = m_ffmpegLocator && m_ffmpegLocator->isValid()
                    && m_magickLocator && m_magickLocator->isValid();
    if (!ready) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               trId("common.warning"),
                               trId("synergy.notice.enginesRequired"),
                               3500, this);
        return false;
    }
    return true;
}

bool SynergyPage::ensureVideoSelected(int tabIndex)
{
    const QString path = m_videoPaths[tabIndex];
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               trId("common.warning"),
                               trId("synergy.notice.selectVideo"),
                               3000, this);
        return false;
    }
    return true;
}

void SynergyPage::browseVideoForTab(int tabIndex)
{
    const QString path = QFileDialog::getOpenFileName(
        this, trId("nav.video"), QString(), videoFileFilter());
    if (!path.isEmpty()) {
        loadVideoForTab(tabIndex, path);
    }
}

void SynergyPage::loadVideoForTab(int tabIndex, const QString &path)
{
    if (tabIndex < 0 || tabIndex >= TabCount || path.isEmpty()) {
        return;
    }
    m_videoPaths[tabIndex] = path;
    m_durations[tabIndex] = 0.0;
    m_inputEdits[tabIndex]->setText(path);
    updateDurationLabel(tabIndex);
    startProbe(tabIndex, path);
}

void SynergyPage::browseCardIcon()
{
    const QString path = QFileDialog::getOpenFileName(
        this, trId("common.image"), QString(), imageFileFilter());
    if (!path.isEmpty()) {
        m_cardIconEdit->setText(path);
    }
}

void SynergyPage::startProbe(int tabIndex, const QString &path)
{
    if (tabIndex < 0 || tabIndex >= TabCount || path.isEmpty()) {
        return;
    }

    const quint64 gen = ++m_probeGen[tabIndex];
    if (m_probeWatchers[tabIndex]) {
        disconnect(m_probeWatchers[tabIndex], nullptr, this, nullptr);
        m_probeWatchers[tabIndex]->cancel();
    }

    if (!m_ffmpegLocator || !m_ffmpegLocator->isValid()) {
        return;
    }
    const QString ffprobePath = m_ffmpegLocator->ffprobePath();
    if (ffprobePath.isEmpty()) {
        return;
    }

    auto *watcher = new QFutureWatcher<MediaFile>();
    m_probeWatchers[tabIndex] = watcher;

    connect(watcher, &QFutureWatcher<MediaFile>::finished, this, [this, watcher, tabIndex, gen]() {
        if (m_probeGen[tabIndex] != gen) {
            return;
        }
        const MediaFile info = watcher->result();
        m_durations[tabIndex] = info.duration > 0.0 ? info.duration : 0.0;
        updateDurationLabel(tabIndex);
    });
    connect(watcher, &QFutureWatcher<MediaFile>::finished, watcher, &QObject::deleteLater);

    watcher->setFuture(QtConcurrent::run([ffprobePath, path]() -> MediaFile {
        return runFfprobeSnapshot(ffprobePath, path);
    }));
}

void SynergyPage::updateDurationLabel(int tabIndex)
{
    if (tabIndex < 0 || tabIndex >= TabCount || !m_durationLabels[tabIndex]) {
        return;
    }
    m_durationLabels[tabIndex]->setText(
        QStringLiteral("%1: %2").arg(trId("common.duration"),
                                     formatDurationText(m_durations[tabIndex])));
}

void SynergyPage::enqueuePlan(const SynergyJobPlan &plan,
                              JobType type,
                              const QStringList &inputs,
                              const QString &jobName)
{
    if (!m_queue) {
        return;
    }
    if (!plan.valid || plan.steps.isEmpty()) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               trId("common.warning"),
                               plan.error,
                               3500, this);
        return;
    }

    auto *job = new Job();
    const JobStep &firstStep = plan.steps.first();
    job->setEngine(firstStep.hasEngineOverride ? firstStep.engine : JobEngine::FFmpeg);
    job->setType(type);
    job->setInputFiles(inputs);
    job->setOutputFile(plan.outputPath);
    job->setTotalDuration(plan.totalDuration);
    job->setName(jobName);
    job->setCommandSequence(firstStep.program, plan.steps, plan.workspaceFiles);
    m_queue->addJob(job);

    ElaMessageBar::success(ElaMessageBarType::TopRight,
                           trId("common.success"),
                           trId("synergy.notice.enqueued"),
                           2500, this);
}

void SynergyPage::generateContactSheet()
{
    if (!ensureEnginesReady() || !ensureVideoSelected(TabContactSheet)) {
        return;
    }

    const QString inputPath = m_videoPaths[TabContactSheet];
    const QString ext = m_csFormatCombo->currentText().toLower();
    const QString outputPath = OutputNaming::ensureUniquePath(
        OutputNaming::build(inputPath, QStringLiteral("{name}_sheet"), ext));
    const QString bgColor = m_csBgColorCombo->currentText();

    ContactSheetOptions opts;
    opts.inputVideoPath = inputPath;
    opts.outputImagePath = outputPath;
    opts.videoDurationSec = m_durations[TabContactSheet];
    opts.columns = m_csColsSpin->value();
    opts.rows = m_csRowsSpin->value();
    opts.tileWidth = m_csTileWidthSpin->value();
    opts.spacing = m_csSpacingSpin->value();
    opts.backgroundColor = bgColor;
    opts.textColor = (bgColor.compare(QStringLiteral("white"), Qt::CaseInsensitive) == 0)
                         ? QStringLiteral("black")
                         : QStringLiteral("white");
    opts.headerTitle = m_csHeaderTitleEdit->text().trimmed();
    opts.quality = m_csQualitySpin->value();

    const SynergyJobPlan plan = MediaSynergyBuilder::buildContactSheet(
        m_ffmpegLocator->ffmpegPath(), m_magickLocator->magickPath(), opts);
    const QString name = QStringLiteral("%1: %2").arg(
        trId("synergy.tab.contactSheet"), QFileInfo(outputPath).fileName());
    enqueuePlan(plan, JobType::ImageOperation, {inputPath}, name);
}

void SynergyPage::generateOverlayCard()
{
    if (!ensureEnginesReady() || !ensureVideoSelected(TabOverlayCard)) {
        return;
    }

    const QString inputPath = m_videoPaths[TabOverlayCard];
    const QString outputPath = OutputNaming::ensureUniquePath(
        OutputNaming::build(inputPath, QStringLiteral("{name}_card"), QStringLiteral("mp4")));
    const QString iconPath = m_cardIconEdit->text().trimmed();

    OverlayCardOptions opts;
    opts.inputVideoPath = inputPath;
    opts.outputVideoPath = outputPath;
    opts.videoDurationSec = m_durations[TabOverlayCard];
    opts.titleText = m_cardTitleEdit->text().trimmed();
    opts.subtitleText = m_cardSubtitleEdit->text().trimmed();
    opts.iconImagePath = iconPath;
    opts.position = m_cardPositionCombo->currentData().toString();
    opts.margin = m_cardMarginSpin->value();
    opts.cardBgColor = m_cardBgColorCombo->currentText();
    opts.textColor = m_cardTextColorCombo->currentText();
    opts.accentColor = m_cardAccentColorCombo->currentText();
    opts.cardWidth = m_cardWidthSpin->value();
    opts.cardHeight = m_cardHeightSpin->value();
    opts.cornerRadius = m_cardRadiusSpin->value();
    opts.startTimeSec = m_cardStartSpin->value();
    opts.endTimeSec = m_cardEndSpin->value();
    opts.crf = m_cardCrfSpin->value();

    QStringList inputs{inputPath};
    if (!iconPath.isEmpty()) {
        inputs.append(iconPath);
    }

    const SynergyJobPlan plan = MediaSynergyBuilder::buildOverlayCardVideo(
        m_ffmpegLocator->ffmpegPath(), m_magickLocator->magickPath(), opts);
    const QString name = QStringLiteral("%1: %2").arg(
        trId("synergy.tab.overlayCard"), QFileInfo(outputPath).fileName());
    enqueuePlan(plan, JobType::VideoOperation, inputs, name);
}

void SynergyPage::generateOptimizedAnim()
{
    if (!ensureEnginesReady() || !ensureVideoSelected(TabOptimizedAnim)) {
        return;
    }

    const QString inputPath = m_videoPaths[TabOptimizedAnim];
    const QString ext = m_animFormatCombo->currentText().toLower();
    const QString outputPath = OutputNaming::ensureUniquePath(
        OutputNaming::build(inputPath, QStringLiteral("{name}_anim"), ext));

    OptimizedAnimOptions opts;
    opts.inputVideoPath = inputPath;
    opts.outputPath = outputPath;
    opts.startSec = m_animStartSpin->value();
    opts.durationSec = m_animDurationSpin->value();
    opts.fps = m_animFpsSpin->value();
    opts.width = m_animWidthSpin->value();
    opts.format = ext;
    opts.loopCount = m_animLoopSpin->value();
    opts.maxColors = m_animMaxColorsSpin->value();
    opts.fuzzPercent = m_animFuzzSpin->value();
    opts.quality = m_animQualitySpin->value();
    opts.autoTrim = m_animAutoTrimCheck->isChecked();
    opts.sharpen = m_animSharpenCheck->isChecked();
    opts.saturation = m_animSaturationSpin->value();

    const SynergyJobPlan plan = MediaSynergyBuilder::buildOptimizedAnimation(
        m_ffmpegLocator->ffmpegPath(), m_magickLocator->magickPath(), opts);
    const QString name = QStringLiteral("%1: %2").arg(
        trId("synergy.tab.optimizedAnim"), QFileInfo(outputPath).fileName());
    enqueuePlan(plan, JobType::ImageOperation, {inputPath}, name);
}

void SynergyPage::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        m_isDragHover = true;
        event->acceptProposedAction();
        update();
    }
}

void SynergyPage::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event);
    m_isDragHover = false;
    update();
}

void SynergyPage::dropEvent(QDropEvent *event)
{
    m_isDragHover = false;
    update();
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.isEmpty()) {
        return;
    }
    const QString localPath = urls.first().toLocalFile();
    if (!localPath.isEmpty()) {
        const int idx = m_stackedWidget ? m_stackedWidget->currentIndex() : TabContactSheet;
        loadVideoForTab(idx, localPath);
        event->acceptProposedAction();
    }
}

void SynergyPage::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QStyleOption opt;
    opt.initFrom(this);
    QPainter p(this);
    style()->drawPrimitive(QStyle::PE_Widget, &opt, &p, this);
    if (m_isDragHover) {
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(0, 120, 212, 220), 2, Qt::DashLine));
        p.setBrush(QColor(0, 120, 212, 20));
        p.drawRoundedRect(rect().adjusted(10, 10, -10, -10), 10, 10);
    }
}

void SynergyPage::retranslateUi()
{
    const int currentIdx = m_pivot->getCurrentIndex();
    if (!m_csTabTitle.isEmpty()) {
        m_pivot->removePivot(m_csTabTitle);
        m_pivot->removePivot(m_cardTabTitle);
        m_pivot->removePivot(m_animTabTitle);
    }
    m_csTabTitle = trId("synergy.tab.contactSheet");
    m_cardTabTitle = trId("synergy.tab.overlayCard");
    m_animTabTitle = trId("synergy.tab.optimizedAnim");
    m_pivot->appendPivot(m_csTabTitle);
    m_pivot->appendPivot(m_cardTabTitle);
    m_pivot->appendPivot(m_animTabTitle);
    if (currentIdx >= 0 && currentIdx < m_stackedWidget->count()) {
        m_pivot->setCurrentIndex(currentIdx);
    }

    m_titleLabel->setText(trId("synergy.title"));
    updateEngineStatus();

    const QString sourceLabel = trId("common.source") + QStringLiteral(":");
    const QString browseLabel = trId("common.browse");
    for (int i = 0; i < TabCount; ++i) {
        m_inputCaptions[i]->setText(sourceLabel);
        m_browseButtons[i]->setText(browseLabel);
        updateDurationLabel(i);
    }

    // Tab 1: Contact Sheet
    m_csDescLabel->setText(trId("synergy.cs.desc"));
    m_csGridCaption->setText(trId("synergy.cs.grid") + QStringLiteral(":"));
    m_csTileWidthCaption->setText(trId("synergy.cs.tileWidth") + QStringLiteral(":"));
    m_csSpacingCaption->setText(trId("synergy.cs.spacing") + QStringLiteral(":"));
    m_csBgColorCaption->setText(trId("synergy.cs.bgColor") + QStringLiteral(":"));
    m_csHeaderTitleCaption->setText(trId("synergy.cs.headerTitle") + QStringLiteral(":"));
    m_csHeaderTitleEdit->setPlaceholderText(trId("synergy.cs.headerPlaceholder"));
    m_csFormatCaption->setText(trId("common.format") + QStringLiteral(":"));
    m_csQualityCaption->setText(trId("convert.quality") + QStringLiteral(":"));
    m_csGenerateButton->setText(trId("synergy.cs.generate"));

    // Tab 2: Styled Overlay Card
    m_cardDescLabel->setText(trId("synergy.card.desc"));
    m_cardTitleCaption->setText(trId("synergy.card.titleText") + QStringLiteral(":"));
    m_cardSubtitleCaption->setText(trId("synergy.card.subtitleText") + QStringLiteral(":"));
    m_cardIconCaption->setText(trId("synergy.card.iconImage") + QStringLiteral(":"));
    m_cardIconBrowseButton->setText(browseLabel);
    m_cardIconClearButton->setText(trId("common.clear"));
    m_cardPositionCaption->setText(trId("synergy.card.position") + QStringLiteral(":"));
    m_cardPositionCombo->setItemText(0, trId("video.wm.bottomLeft"));
    m_cardPositionCombo->setItemText(1, trId("video.wm.bottomRight"));
    m_cardPositionCombo->setItemText(2, trId("video.wm.topLeft"));
    m_cardPositionCombo->setItemText(3, trId("video.wm.topRight"));
    m_cardPositionCombo->setItemText(4, trId("video.wm.center"));
    m_cardMarginCaption->setText(trId("synergy.card.margin") + QStringLiteral(":"));
    m_cardSizeCaption->setText(trId("synergy.card.size") + QStringLiteral(":"));
    m_cardRadiusCaption->setText(trId("synergy.card.radius") + QStringLiteral(":"));
    m_cardColorsCaption->setText(trId("synergy.card.colors") + QStringLiteral(":"));
    m_cardTimeRangeCaption->setText(trId("synergy.card.timeRange") + QStringLiteral(":"));
    m_cardCrfCaption->setText(trId("convert.rateControl.crf") + QStringLiteral(":"));
    m_cardGenerateButton->setText(trId("synergy.card.generate"));

    // Tab 3: Optimized Animation
    m_animDescLabel->setText(trId("synergy.anim.desc"));
    m_animTimeRangeCaption->setText(trId("synergy.anim.timeRange") + QStringLiteral(":"));
    m_animFpsWidthCaption->setText(trId("synergy.anim.fpsWidth") + QStringLiteral(":"));
    m_animFormatCaption->setText(trId("common.format") + QStringLiteral(":"));
    m_animMaxColorsCaption->setText(trId("synergy.anim.maxColors") + QStringLiteral(":"));
    m_animFuzzCaption->setText(trId("synergy.anim.fuzz") + QStringLiteral(":"));
    m_animQualityCaption->setText(trId("convert.quality") + QStringLiteral(":"));
    m_animLoopCaption->setText(trId("animation.loopCount") + QStringLiteral(":"));
    m_animLoopSpin->setSpecialValueText(trId("animation.loop.infinite"));
    m_animPostFxCaption->setText(trId("synergy.anim.postFx") + QStringLiteral(":"));
    m_animAutoTrimCheck->setText(trId("image.autoTrim"));
    m_animSharpenCheck->setText(trId("image.effects.sharpen"));
    m_animSaturationCaption->setText(trId("image.effects.saturation") + QStringLiteral(":"));
    m_animGenerateButton->setText(trId("synergy.anim.generate"));
}
