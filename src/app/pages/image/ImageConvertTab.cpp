#include "ImageConvertTab.h"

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
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaScrollPageArea.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "ffmpeg/FFmpegCommandBuilder.h"
#include "ffmpeg/FFmpegLocator.h"
#include "i18n/TrId.h"
#include "jobs/Job.h"
#include "jobs/JobQueue.h"
#include "magick/MagickCommandBuilder.h"
#include "magick/MagickLocator.h"
#include "output/OutputNaming.h"

namespace {
bool isMagickOnlyFormat(const QString &fmt)
{
    const QString lower = fmt.toLower();
    return lower == QLatin1String("avif")
        || lower == QLatin1String("heic")
        || lower == QLatin1String("tiff")
        || lower == QLatin1String("gif");
}
} // namespace

ImageConvertTab::ImageConvertTab(FFmpegLocator *locator,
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
    connect(m_browseButton, &ElaPushButton::clicked, this, &ImageConvertTab::browseInput);
    previewHeader->addWidget(m_dropHintLabel, 1);
    previewHeader->addWidget(m_browseButton);
    previewLayout->addLayout(previewHeader);

    m_previewLabel = new QLabel(previewCard);
    m_previewLabel->setMinimumSize(300, 240);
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

    // Right Column: Settings Card
    auto *settingsCard = new ElaScrollPageArea(this);
    settingsCard->setMinimumHeight(0);
    settingsCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *form = new QFormLayout(settingsCard);
    form->setContentsMargins(16, 16, 16, 16);
    form->setSpacing(10);

    m_formatCaption = new ElaText(QString(), 13, settingsCard);
    m_formatCombo = new ElaComboBox(settingsCard);
    m_formatCombo->addItems({
        QStringLiteral("png"),
        QStringLiteral("jpg"),
        QStringLiteral("webp"),
        QStringLiteral("avif"),
        QStringLiteral("heic"),
        QStringLiteral("tiff"),
        QStringLiteral("bmp"),
        QStringLiteral("gif")
    });

    m_cropCaption = new ElaText(QString(), 13, settingsCard);
    auto *cropRow = new QHBoxLayout();
    m_cropX = new ElaSpinBox(settingsCard);
    m_cropY = new ElaSpinBox(settingsCard);
    m_cropW = new ElaSpinBox(settingsCard);
    m_cropH = new ElaSpinBox(settingsCard);
    for (ElaSpinBox *spin : {m_cropX, m_cropY, m_cropW, m_cropH}) {
        spin->setRange(0, 20000);
        cropRow->addWidget(spin);
    }

    m_resizeCaption = new ElaText(QString(), 13, settingsCard);
    auto *resizeRow = new QHBoxLayout();
    m_resizeW = new ElaSpinBox(settingsCard);
    m_resizeH = new ElaSpinBox(settingsCard);
    for (ElaSpinBox *spin : {m_resizeW, m_resizeH}) {
        spin->setRange(0, 20000);
        resizeRow->addWidget(spin);
    }
    m_keepAspectCheck = new ElaCheckBox(settingsCard);
    m_keepAspectCheck->setChecked(true);
    resizeRow->addWidget(m_keepAspectCheck);

    m_rotateCaption = new ElaText(QString(), 13, settingsCard);
    m_rotateCombo = new ElaComboBox(settingsCard);
    m_rotateCombo->addItems({
        QStringLiteral("0"),
        QStringLiteral("90"),
        QStringLiteral("180"),
        QStringLiteral("270")
    });

    m_flipCaption = new ElaText(QString(), 13, settingsCard);
    auto *flipRow = new QHBoxLayout();
    m_flipH = new ElaCheckBox(settingsCard);
    m_flipV = new ElaCheckBox(settingsCard);
    flipRow->addWidget(m_flipH);
    flipRow->addWidget(m_flipV);
    flipRow->addStretch();

    m_qualityCaption = new ElaText(QString(), 13, settingsCard);
    m_qualitySpin = new ElaSpinBox(settingsCard);
    m_qualitySpin->setRange(1, 100);
    m_qualitySpin->setValue(90);

    m_targetSizeCaption = new ElaText(QString(), 13, settingsCard);
    m_targetSizeSpin = new ElaSpinBox(settingsCard);
    m_targetSizeSpin->setRange(0, 102400);
    m_targetSizeSpin->setValue(0);
    m_targetSizeSpin->setSuffix(QStringLiteral(" KB"));

    m_backgroundCaption = new ElaText(QString(), 13, settingsCard);
    m_backgroundCombo = new ElaComboBox(settingsCard);
    m_backgroundCombo->addItems({
        QStringLiteral("white"),
        QStringLiteral("black"),
        QStringLiteral("transparent")
    });

    auto *flagsRow = new QHBoxLayout();
    m_stripExifCheck = new ElaCheckBox(settingsCard);
    m_autoTrimCheck = new ElaCheckBox(settingsCard);
    m_autoOrientCheck = new ElaCheckBox(settingsCard);
    m_autoOrientCheck->setChecked(true);
    flagsRow->addWidget(m_stripExifCheck);
    flagsRow->addWidget(m_autoTrimCheck);
    flagsRow->addWidget(m_autoOrientCheck);
    flagsRow->addStretch();

    form->addRow(m_formatCaption, m_formatCombo);
    form->addRow(m_cropCaption, cropRow);
    form->addRow(m_resizeCaption, resizeRow);
    form->addRow(m_rotateCaption, m_rotateCombo);
    form->addRow(m_flipCaption, flipRow);
    form->addRow(m_qualityCaption, m_qualitySpin);
    form->addRow(m_targetSizeCaption, m_targetSizeSpin);
    form->addRow(m_backgroundCaption, m_backgroundCombo);
    form->addRow(QString(), flagsRow);

    auto *rightWrapper = new QVBoxLayout();
    rightWrapper->setContentsMargins(0, 0, 0, 0);
    rightWrapper->setSpacing(10);
    rightWrapper->addWidget(settingsCard);
    rightWrapper->addStretch();
    body->addLayout(rightWrapper, 1);

    root->addLayout(body, 1);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->addStretch();
    m_addButton = new ElaPushButton(this);
    m_addButton->setFixedHeight(38);
    m_addButton->setMinimumWidth(140);
    connect(m_addButton, &ElaPushButton::clicked, this, &ImageConvertTab::addToQueue);
    buttonRow->addWidget(m_addButton);
    root->addLayout(buttonRow);

    retranslateUi();
}

ImageConvertTab::~ImageConvertTab()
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

void ImageConvertTab::setEngineMode(int mode)
{
    m_engineMode = mode;
}

void ImageConvertTab::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        m_isDragHover = true;
        event->acceptProposedAction();
        update();
    }
}

void ImageConvertTab::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event)
    m_isDragHover = false;
    update();
}

void ImageConvertTab::dropEvent(QDropEvent *event)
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

void ImageConvertTab::paintEvent(QPaintEvent *event)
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

void ImageConvertTab::browseInput()
{
    const QString path = QFileDialog::getOpenFileName(
        this, trId("image.title"), QString(),
        QStringLiteral("Image files (*.png *.jpg *.jpeg *.webp *.avif *.heic *.heif *.bmp *.tiff *.tif *.gif);;All files (*)"));
    if (!path.isEmpty()) {
        loadInputFile(path);
    }
}

void ImageConvertTab::loadInputFile(const QString &path)
{
    m_inputFile = path;
    m_fileLabel->setText(path);
    startPreview();
}

void ImageConvertTab::startPreview()
{
    if (m_inputFile.isEmpty()) return;

    const quint64 gen = ++m_previewGen;
    if (m_previewWatcher) {
        m_previewWatcher->cancel();
        m_previewWatcher.clear();
    }

    const QString path = m_inputFile;
    const QSize target = m_previewLabel->size().boundedTo(QSize(1024, 1024)).expandedTo(QSize(300, 240));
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

void ImageConvertTab::addToQueue()
{
    if (!m_queue) return;
    if (m_inputFile.isEmpty()) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.selectInput"), 3000, this);
        return;
    }

    const QString fmt = m_formatCombo->currentText().toLower();
    const bool magickValid = m_magickLocator && m_magickLocator->isValid();
    const bool needMagickFmt = isMagickOnlyFormat(fmt);
    const bool hasMagickOpts = m_stripExifCheck->isChecked()
                            || m_autoTrimCheck->isChecked()
                            || m_targetSizeSpin->value() > 0;

    bool useMagick = false;
    if (m_engineMode == 1) {
        if (!magickValid) {
            ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                                   trId("image.notice.magickRequired"), 3500, this);
            return;
        }
        useMagick = true;
    } else if (m_engineMode == 0) {
        useMagick = magickValid;
    }

    if (!useMagick && needMagickFmt) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.magickRequired"), 3500, this);
        return;
    }
    if (!useMagick && hasMagickOpts) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.magickRequired"), 3500, this);
    }

    const QString outputPath = OutputNaming::ensureUniquePath(
        OutputNaming::build(m_inputFile, QStringLiteral("{name}.{format}"), fmt));

    auto *job = new Job();
    job->setType(JobType::ImageOperation);
    job->setInputFiles({m_inputFile});
    job->setOutputFile(outputPath);
    job->setName(trId("image.job").arg(QFileInfo(m_inputFile).fileName()));

    if (useMagick) {
        MagickConvertOptions opts;
        opts.inputPath = m_inputFile;
        opts.outputPath = outputPath;
        opts.outputFormat = fmt;
        opts.cropX = m_cropX->value();
        opts.cropY = m_cropY->value();
        opts.cropW = m_cropW->value();
        opts.cropH = m_cropH->value();
        opts.resizeW = m_resizeW->value();
        opts.resizeH = m_resizeH->value();
        opts.keepAspect = m_keepAspectCheck->isChecked();
        opts.rotateDegrees = m_rotateCombo->currentText().toInt();
        opts.flipH = m_flipH->isChecked();
        opts.flipV = m_flipV->isChecked();
        opts.quality = m_qualitySpin->value();
        opts.targetSizeKb = m_targetSizeSpin->value();
        opts.stripMetadata = m_stripExifCheck->isChecked();
        opts.autoTrim = m_autoTrimCheck->isChecked();
        opts.autoOrient = m_autoOrientCheck->isChecked();
        opts.backgroundColor = m_backgroundCombo->currentText();

        const QStringList args = MagickCommandBuilder::buildConvert(opts);
        job->setEngine(JobEngine::ImageMagick);
        job->setCommand(m_magickLocator->magickPath(), args);
    } else {
        if (!m_locator || !m_builder) {
            delete job;
            return;
        }
        const QString ffmpegFmt = (fmt == QLatin1String("jpg")) ? QStringLiteral("jpeg") : fmt;
        const QStringList args = m_builder->buildImageOperation(
            m_inputFile, outputPath,
            m_cropX->value(), m_cropY->value(), m_cropW->value(), m_cropH->value(),
            m_resizeW->value(), m_resizeH->value(),
            m_rotateCombo->currentText().toInt(),
            m_flipH->isChecked(), m_flipV->isChecked(),
            ffmpegFmt,
            m_qualitySpin->value());
        job->setEngine(JobEngine::FFmpeg);
        job->setCommand(m_locator->ffmpegPath(), args);
    }

    m_queue->addJob(job);
    ElaMessageBar::success(ElaMessageBarType::TopRight, trId("common.success"),
                           trId("image.notice.enqueued"), 2500, this);
}

void ImageConvertTab::retranslateUi()
{
    m_dropHintLabel->setText(trId("image.dropHint"));
    m_browseButton->setText(trId("common.browse"));
    m_formatCaption->setText(trId("convert.outputFormat") + QStringLiteral(":"));
    m_cropCaption->setText(trId("image.crop") + QStringLiteral(":"));
    m_resizeCaption->setText(trId("image.resize") + QStringLiteral(":"));
    m_keepAspectCheck->setText(trId("image.keepAspect"));
    m_rotateCaption->setText(trId("image.rotate") + QStringLiteral(":"));
    m_flipCaption->setText(trId("image.flip") + QStringLiteral(":"));
    m_flipH->setText(trId("image.flipH"));
    m_flipV->setText(trId("image.flipV"));
    m_qualityCaption->setText(trId("convert.quality") + QStringLiteral(":"));
    m_targetSizeCaption->setText(trId("image.targetSizeKb") + QStringLiteral(":"));
    m_backgroundCaption->setText(trId("image.background") + QStringLiteral(":"));
    m_stripExifCheck->setText(trId("image.stripExif"));
    m_autoTrimCheck->setText(trId("image.autoTrim"));
    m_autoOrientCheck->setText(trId("image.autoOrient"));
    m_addButton->setText(trId("convert.addToQueue"));
}
