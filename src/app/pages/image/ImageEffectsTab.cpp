#include "ImageEffectsTab.h"

#include <QtConcurrent/QtConcurrentRun>

#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QStyle>
#include <QStyleOption>
#include <QUrl>
#include <QVBoxLayout>

#include "ElaCheckBox.h"
#include "ElaComboBox.h"
#include "ElaDoubleSpinBox.h"
#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaScrollPageArea.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "i18n/TrId.h"
#include "jobs/Job.h"
#include "jobs/JobQueue.h"
#include "magick/MagickCommandBuilder.h"
#include "magick/MagickLocator.h"
#include "output/OutputNaming.h"

ImageEffectsTab::ImageEffectsTab(FFmpegLocator *locator,
                                 FFmpegCommandBuilder *builder,
                                 JobQueue *queue,
                                 MagickLocator *magickLocator,
                                 QWidget *parent)
    : QWidget(parent)
    , m_locator(locator)
    , m_builder(builder)
    , m_queue(queue)
    , m_magickLocator(magickLocator)
{
    setAcceptDrops(true);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 8, 0, 0);
    root->setSpacing(14);

    auto *body = new QHBoxLayout();
    body->setSpacing(16);

    // Left Column: Preview Card
    auto *previewCard = new ElaScrollPageArea(this);
    previewCard->setMinimumHeight(0);
    previewCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *previewLayout = new QVBoxLayout(previewCard);
    previewLayout->setContentsMargins(16, 16, 16, 16);
    previewLayout->setSpacing(10);

    auto *previewHeader = new QHBoxLayout();
    m_dropHintLabel = new ElaText(QString(), 13, previewCard);
    m_dropHintLabel->setTextPixelSize(12);
    m_dropHintLabel->setStyleSheet(QStringLiteral("color: #888888;"));
    m_browseButton = new ElaPushButton(previewCard);
    m_browseButton->setFixedHeight(32);
    connect(m_browseButton, &ElaPushButton::clicked, this, &ImageEffectsTab::browseInput);
    previewHeader->addWidget(m_dropHintLabel, 1);
    previewHeader->addWidget(m_browseButton);
    previewLayout->addLayout(previewHeader);

    m_previewLabel = new QLabel(previewCard);
    m_previewLabel->setMinimumSize(280, 220);
    m_previewLabel->setAlignment(Qt::AlignCenter);
    m_previewLabel->setStyleSheet(QStringLiteral("QLabel { background: rgba(128, 128, 128, 0.08); border-radius: 6px; }"));
    m_previewLabel->setScaledContents(false);

    m_fileLabel = new ElaText(QString(), 13, previewCard);
    m_fileLabel->setTextPixelSize(12);
    m_fileLabel->setWordWrap(true);
    m_fileLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    previewLayout->addWidget(m_previewLabel, 1);
    previewLayout->addWidget(m_fileLabel);
    body->addWidget(previewCard, 1);

    // Right Column: Effects Settings Card
    auto *settingsCard = new ElaScrollPageArea(this);
    settingsCard->setMinimumHeight(0);
    settingsCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *form = new QFormLayout(settingsCard);
    form->setContentsMargins(16, 16, 16, 16);
    form->setSpacing(9);

    m_wmTextCaption = new ElaText(QString(), 13, settingsCard);
    m_wmTextEdit = new ElaLineEdit(settingsCard);

    m_wmImageCaption = new ElaText(QString(), 13, settingsCard);
    auto *wmImgRow = new QHBoxLayout();
    m_wmImageEdit = new ElaLineEdit(settingsCard);
    m_wmImageEdit->setReadOnly(true);
    m_wmImageBrowseButton = new ElaPushButton(settingsCard);
    connect(m_wmImageBrowseButton, &ElaPushButton::clicked, this, &ImageEffectsTab::browseWatermarkImage);
    wmImgRow->addWidget(m_wmImageEdit, 1);
    wmImgRow->addWidget(m_wmImageBrowseButton);

    m_wmPosCaption = new ElaText(QString(), 13, settingsCard);
    m_wmPosCombo = new ElaComboBox(settingsCard);
    m_wmPosCombo->addItem(QStringLiteral("top-left"), QStringLiteral("top-left"));
    m_wmPosCombo->addItem(QStringLiteral("top-right"), QStringLiteral("top-right"));
    m_wmPosCombo->addItem(QStringLiteral("bottom-left"), QStringLiteral("bottom-left"));
    m_wmPosCombo->addItem(QStringLiteral("bottom-right"), QStringLiteral("bottom-right"));
    m_wmPosCombo->addItem(QStringLiteral("center"), QStringLiteral("center"));
    m_wmPosCombo->setCurrentIndex(3);

    m_wmOpacityCaption = new ElaText(QString(), 13, settingsCard);
    m_wmOpacitySpin = new ElaSpinBox(settingsCard);
    m_wmOpacitySpin->setRange(0, 100);
    m_wmOpacitySpin->setValue(70);
    m_wmOpacitySpin->setSuffix(QStringLiteral(" %"));

    m_roundedCaption = new ElaText(QString(), 13, settingsCard);
    m_roundedSpin = new ElaSpinBox(settingsCard);
    m_roundedSpin->setRange(0, 200);
    m_roundedSpin->setValue(0);
    m_roundedSpin->setSuffix(QStringLiteral(" px"));

    m_borderWidthCaption = new ElaText(QString(), 13, settingsCard);
    auto *borderRow = new QHBoxLayout();
    m_borderWidthSpin = new ElaSpinBox(settingsCard);
    m_borderWidthSpin->setRange(0, 100);
    m_borderWidthSpin->setValue(0);
    m_borderWidthSpin->setSuffix(QStringLiteral(" px"));
    m_borderColorCaption = new ElaText(QString(), 13, settingsCard);
    m_borderColorCombo = new ElaComboBox(settingsCard);
    m_borderColorCombo->addItems({
        QStringLiteral("white"),
        QStringLiteral("black"),
        QStringLiteral("transparent"),
        QStringLiteral("#e5e5e5"),
        QStringLiteral("#333333"),
        QStringLiteral("#0078d4")
    });
    borderRow->addWidget(m_borderWidthSpin);
    borderRow->addWidget(m_borderColorCaption);
    borderRow->addWidget(m_borderColorCombo);

    m_brightnessCaption = new ElaText(QString(), 13, settingsCard);
    m_brightnessSpin = new ElaSpinBox(settingsCard);
    m_brightnessSpin->setRange(0, 200);
    m_brightnessSpin->setValue(100);
    m_brightnessSpin->setSuffix(QStringLiteral(" %"));

    m_saturationCaption = new ElaText(QString(), 13, settingsCard);
    m_saturationSpin = new ElaSpinBox(settingsCard);
    m_saturationSpin->setRange(0, 200);
    m_saturationSpin->setValue(100);
    m_saturationSpin->setSuffix(QStringLiteral(" %"));

    m_sharpenCaption = new ElaText(QString(), 13, settingsCard);
    m_sharpenSpin = new ElaDoubleSpinBox(settingsCard);
    m_sharpenSpin->setRange(0.0, 5.0);
    m_sharpenSpin->setSingleStep(0.1);
    m_sharpenSpin->setDecimals(1);
    m_sharpenSpin->setValue(0.0);

    auto *flagsRow = new QHBoxLayout();
    m_grayscaleCheck = new ElaCheckBox(settingsCard);
    m_autoLevelCheck = new ElaCheckBox(settingsCard);
    flagsRow->addWidget(m_grayscaleCheck);
    flagsRow->addWidget(m_autoLevelCheck);
    flagsRow->addStretch();

    m_formatCaption = new ElaText(QString(), 13, settingsCard);
    auto *outRow = new QHBoxLayout();
    m_formatCombo = new ElaComboBox(settingsCard);
    m_formatCombo->addItems({
        QStringLiteral("png"),
        QStringLiteral("jpg"),
        QStringLiteral("webp"),
        QStringLiteral("avif"),
        QStringLiteral("tiff")
    });
    m_qualityCaption = new ElaText(QString(), 13, settingsCard);
    m_qualitySpin = new ElaSpinBox(settingsCard);
    m_qualitySpin->setRange(1, 100);
    m_qualitySpin->setValue(92);
    outRow->addWidget(m_formatCombo);
    outRow->addWidget(m_qualityCaption);
    outRow->addWidget(m_qualitySpin);

    form->addRow(m_wmTextCaption, m_wmTextEdit);
    form->addRow(m_wmImageCaption, wmImgRow);
    form->addRow(m_wmPosCaption, m_wmPosCombo);
    form->addRow(m_wmOpacityCaption, m_wmOpacitySpin);
    form->addRow(m_roundedCaption, m_roundedSpin);
    form->addRow(m_borderWidthCaption, borderRow);
    form->addRow(m_brightnessCaption, m_brightnessSpin);
    form->addRow(m_saturationCaption, m_saturationSpin);
    form->addRow(m_sharpenCaption, m_sharpenSpin);
    form->addRow(QString(), flagsRow);
    form->addRow(m_formatCaption, outRow);

    auto *rightWrapper = new QVBoxLayout();
    rightWrapper->setContentsMargins(0, 0, 0, 0);
    rightWrapper->setSpacing(10);
    rightWrapper->addWidget(settingsCard);
    rightWrapper->addStretch();
    body->addLayout(rightWrapper, 1);

    root->addLayout(body, 1);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->addStretch();
    m_applyButton = new ElaPushButton(this);
    m_applyButton->setFixedHeight(38);
    m_applyButton->setMinimumWidth(160);
    connect(m_applyButton, &ElaPushButton::clicked, this, &ImageEffectsTab::applyEffects);
    buttonRow->addWidget(m_applyButton);
    root->addLayout(buttonRow);

    retranslateUi();
}

ImageEffectsTab::~ImageEffectsTab()
{
    ++m_previewGen;
    if (m_previewWatcher) {
        disconnect(m_previewWatcher, nullptr, this, nullptr);
        if (m_previewWatcher->isRunning()) {
            m_previewWatcher->cancel();
            m_previewWatcher->waitForFinished();
        }
    }
}

void ImageEffectsTab::setEngineMode(int mode)
{
    m_engineMode = mode;
}

void ImageEffectsTab::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        m_isDragHover = true;
        event->acceptProposedAction();
        update();
    }
}

void ImageEffectsTab::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event)
    m_isDragHover = false;
    update();
}

void ImageEffectsTab::dropEvent(QDropEvent *event)
{
    m_isDragHover = false;
    update();
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;
    const QString path = urls.first().toLocalFile();
    if (!path.isEmpty() && QFileInfo(path).isFile()) {
        loadInputFile(path);
    }
    event->acceptProposedAction();
}

void ImageEffectsTab::paintEvent(QPaintEvent *event)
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
        p.drawRoundedRect(rect().adjusted(6, 6, -6, -6), 10, 10);
    }
}

void ImageEffectsTab::browseInput()
{
    const QString path = QFileDialog::getOpenFileName(
        this, trId("image.tab.effects"), QString(),
        QStringLiteral("Image files (*.png *.jpg *.jpeg *.webp *.avif *.heic *.heif *.bmp *.tiff *.tif *.gif);;All files (*)"));
    if (!path.isEmpty()) {
        loadInputFile(path);
    }
}

void ImageEffectsTab::browseWatermarkImage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, trId("image.effects.watermarkImage"), QString(),
        QStringLiteral("Image files (*.png *.webp *.svg *.jpg *.jpeg *.bmp);;All files (*)"));
    if (!path.isEmpty()) {
        m_wmImageEdit->setText(path);
    }
}

void ImageEffectsTab::loadInputFile(const QString &path)
{
    m_inputFile = path;
    m_fileLabel->setText(path);
    startPreview();
}

void ImageEffectsTab::startPreview()
{
    if (m_inputFile.isEmpty()) return;

    const quint64 gen = ++m_previewGen;
    if (m_previewWatcher) {
        m_previewWatcher->cancel();
        m_previewWatcher.clear();
    }

    const QString path = m_inputFile;
    const QSize target = m_previewLabel->size().boundedTo(QSize(1024, 1024)).expandedTo(QSize(280, 220));
    auto *watcher = new QFutureWatcher<QImage>(this);
    m_previewWatcher = watcher;
    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, gen]() {
        if (gen == m_previewGen && !watcher->isCanceled()) {
            const QImage img = watcher->result();
            if (!img.isNull()) {
                m_previewLabel->setPixmap(QPixmap::fromImage(img));
            } else {
                m_previewLabel->clear();
            }
        }
        if (m_previewWatcher == watcher) {
            m_previewWatcher.clear();
        }
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([path, target]() {
        QImage img(path);
        if (img.isNull()) return QImage();
        return img.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }));
}

void ImageEffectsTab::applyEffects()
{
    if (!m_queue) return;
    if (m_inputFile.isEmpty()) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.selectInput"), 3000, this);
        return;
    }

    const bool magickValid = m_magickLocator && m_magickLocator->isValid();
    if (m_engineMode == 2 || !magickValid) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.magickRequired"), 3500, this);
        return;
    }

    const QString fmt = m_formatCombo->currentText().toLower();
    const QString outputPath = OutputNaming::ensureUniquePath(
        OutputNaming::build(m_inputFile, QStringLiteral("{name}_fx.{format}"), fmt));

    MagickEffectsOptions opts;
    opts.inputPath = m_inputFile;
    opts.outputPath = outputPath;
    opts.watermarkText = m_wmTextEdit->text().trimmed();
    opts.watermarkImagePath = m_wmImageEdit->text().trimmed();
    opts.watermarkPosition = m_wmPosCombo->currentData().toString();
    opts.watermarkOpacity = m_wmOpacitySpin->value();
    opts.roundedRadius = m_roundedSpin->value();
    opts.borderWidth = m_borderWidthSpin->value();
    opts.borderColor = m_borderColorCombo->currentText();
    opts.brightness = m_brightnessSpin->value();
    opts.saturation = m_saturationSpin->value();
    opts.sharpenSigma = m_sharpenSpin->value();
    opts.grayscale = m_grayscaleCheck->isChecked();
    opts.autoLevel = m_autoLevelCheck->isChecked();
    opts.quality = m_qualitySpin->value();

    const QStringList args = MagickCommandBuilder::buildEffects(opts);

    auto *job = new Job();
    job->setEngine(JobEngine::ImageMagick);
    job->setType(JobType::ImageOperation);
    job->setInputFiles({m_inputFile});
    job->setOutputFile(outputPath);
    job->setName(trId("image.job").arg(QFileInfo(m_inputFile).fileName()));
    job->setCommand(m_magickLocator->magickPath(), args);
    m_queue->addJob(job);

    ElaMessageBar::success(ElaMessageBarType::TopRight, trId("common.success"),
                           trId("image.notice.enqueued"), 2500, this);
}

void ImageEffectsTab::retranslateUi()
{
    m_dropHintLabel->setText(trId("image.dropHint"));
    m_browseButton->setText(trId("common.browse"));
    m_wmTextCaption->setText(trId("image.effects.watermarkText") + QStringLiteral(":"));
    m_wmImageCaption->setText(trId("image.effects.watermarkImage") + QStringLiteral(":"));
    m_wmImageBrowseButton->setText(trId("common.browse"));
    m_wmPosCaption->setText(trId("image.effects.watermarkPos") + QStringLiteral(":"));
    m_wmOpacityCaption->setText(trId("image.effects.watermarkOpacity") + QStringLiteral(":"));
    m_roundedCaption->setText(trId("image.effects.roundedRadius") + QStringLiteral(":"));
    m_borderWidthCaption->setText(trId("image.effects.borderWidth") + QStringLiteral(":"));
    m_borderColorCaption->setText(trId("image.effects.borderColor") + QStringLiteral(":"));
    m_brightnessCaption->setText(trId("image.effects.brightness") + QStringLiteral(":"));
    m_saturationCaption->setText(trId("image.effects.saturation") + QStringLiteral(":"));
    m_sharpenCaption->setText(trId("image.effects.sharpen") + QStringLiteral(":"));
    m_grayscaleCheck->setText(trId("image.effects.grayscale"));
    m_autoLevelCheck->setText(trId("image.effects.autoLevel"));
    m_formatCaption->setText(trId("convert.outputFormat") + QStringLiteral(":"));
    m_qualityCaption->setText(trId("convert.quality") + QStringLiteral(":"));
    m_applyButton->setText(trId("image.effects.apply"));
}
