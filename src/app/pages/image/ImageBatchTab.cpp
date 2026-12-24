#include "ImageBatchTab.h"

#include <algorithm>

#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QMimeData>
#include <QPainter>
#include <QPen>
#include <QSet>
#include <QStringListModel>
#include <QStyle>
#include <QStyleOption>
#include <QUrl>
#include <QVBoxLayout>

#include "ElaCheckBox.h"
#include "ElaComboBox.h"
#include "ElaLineEdit.h"
#include "ElaListView.h"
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
bool isSupportedImageFile(const QString &path)
{
    static const QStringList kExts = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("webp"), QStringLiteral("avif"), QStringLiteral("heic"),
        QStringLiteral("heif"), QStringLiteral("tiff"), QStringLiteral("tif"),
        QStringLiteral("bmp"), QStringLiteral("gif")
    };
    return kExts.contains(QFileInfo(path).suffix().toLower());
}

bool isMagickOnlyBatchFormat(const QString &fmt)
{
    const QString lower = fmt.toLower();
    return lower == QLatin1String("avif")
        || lower == QLatin1String("heic")
        || lower == QLatin1String("tiff");
}
} // namespace

ImageBatchTab::ImageBatchTab(FFmpegLocator *locator,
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

    // Left Column: File List Card
    auto *leftCard = new ElaScrollPageArea(this);
    leftCard->setMinimumHeight(0);
    leftCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *leftLayout = new QVBoxLayout(leftCard);
    leftLayout->setContentsMargins(16, 16, 16, 16);
    leftLayout->setSpacing(10);

    auto *headerRow = new QHBoxLayout();
    m_listHeader = new ElaText(QString(), 15, leftCard);
    m_listHeader->setStyleSheet(QStringLiteral("font-weight: bold;"));
    m_countLabel = new ElaText(QString(), 12, leftCard);
    m_countLabel->setStyleSheet(QStringLiteral("color: #888888;"));
    headerRow->addWidget(m_listHeader);
    headerRow->addStretch();
    headerRow->addWidget(m_countLabel);
    leftLayout->addLayout(headerRow);

    m_fileView = new ElaListView(leftCard);
    m_fileView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_fileView->setItemHeight(32);
    m_fileView->setIsTransparent(true);
    m_fileModel = new QStringListModel(this);
    m_fileView->setModel(m_fileModel);
    leftLayout->addWidget(m_fileView, 1);

    auto *btnRow = new QHBoxLayout();
    m_addFilesButton = new ElaPushButton(leftCard);
    m_removeButton = new ElaPushButton(leftCard);
    m_clearButton = new ElaPushButton(leftCard);
    connect(m_addFilesButton, &ElaPushButton::clicked, this, &ImageBatchTab::addFiles);
    connect(m_removeButton, &ElaPushButton::clicked, this, &ImageBatchTab::removeSelected);
    connect(m_clearButton, &ElaPushButton::clicked, this, &ImageBatchTab::clearList);
    btnRow->addWidget(m_addFilesButton);
    btnRow->addWidget(m_removeButton);
    btnRow->addWidget(m_clearButton);
    btnRow->addStretch();
    leftLayout->addLayout(btnRow);

    body->addWidget(leftCard, 1);

    // Right Column: Batch Settings Card
    auto *settingsCard = new ElaScrollPageArea(this);
    settingsCard->setMinimumHeight(0);
    settingsCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *form = new QFormLayout(settingsCard);
    form->setContentsMargins(16, 16, 16, 16);
    form->setSpacing(10);

    m_outputDirCaption = new ElaText(QString(), 13, settingsCard);
    auto *dirRow = new QHBoxLayout();
    m_outputDirEdit = new ElaLineEdit(settingsCard);
    m_outputDirEdit->setReadOnly(true);
    m_outputDirButton = new ElaPushButton(settingsCard);
    connect(m_outputDirButton, &ElaPushButton::clicked, this, &ImageBatchTab::browseOutputDir);
    dirRow->addWidget(m_outputDirEdit, 1);
    dirRow->addWidget(m_outputDirButton);

    m_formatCaption = new ElaText(QString(), 13, settingsCard);
    m_formatCombo = new ElaComboBox(settingsCard);
    m_formatCombo->addItems({
        QStringLiteral("webp"),
        QStringLiteral("avif"),
        QStringLiteral("jpg"),
        QStringLiteral("png"),
        QStringLiteral("heic"),
        QStringLiteral("tiff")
    });

    m_maxDimCaption = new ElaText(QString(), 13, settingsCard);
    auto *dimRow = new QHBoxLayout();
    m_maxWidthSpin = new ElaSpinBox(settingsCard);
    m_maxHeightSpin = new ElaSpinBox(settingsCard);
    for (ElaSpinBox *spin : {m_maxWidthSpin, m_maxHeightSpin}) {
        spin->setRange(0, 20000);
        dimRow->addWidget(spin);
    }
    m_keepAspectCheck = new ElaCheckBox(settingsCard);
    m_keepAspectCheck->setChecked(true);
    dimRow->addWidget(m_keepAspectCheck);

    m_qualityCaption = new ElaText(QString(), 13, settingsCard);
    m_qualitySpin = new ElaSpinBox(settingsCard);
    m_qualitySpin->setRange(1, 100);
    m_qualitySpin->setValue(85);

    m_targetSizeCaption = new ElaText(QString(), 13, settingsCard);
    m_targetSizeSpin = new ElaSpinBox(settingsCard);
    m_targetSizeSpin->setRange(0, 102400);
    m_targetSizeSpin->setValue(0);
    m_targetSizeSpin->setSuffix(QStringLiteral(" KB"));

    auto *flagsRow = new QHBoxLayout();
    m_stripExifCheck = new ElaCheckBox(settingsCard);
    m_autoTrimCheck = new ElaCheckBox(settingsCard);
    flagsRow->addWidget(m_stripExifCheck);
    flagsRow->addWidget(m_autoTrimCheck);
    flagsRow->addStretch();

    form->addRow(m_outputDirCaption, dirRow);
    form->addRow(m_formatCaption, m_formatCombo);
    form->addRow(m_maxDimCaption, dimRow);
    form->addRow(m_qualityCaption, m_qualitySpin);
    form->addRow(m_targetSizeCaption, m_targetSizeSpin);
    form->addRow(QString(), flagsRow);

    auto *rightWrapper = new QVBoxLayout();
    rightWrapper->setContentsMargins(0, 0, 0, 0);
    rightWrapper->setSpacing(10);
    rightWrapper->addWidget(settingsCard);
    rightWrapper->addStretch();
    body->addLayout(rightWrapper, 1);

    root->addLayout(body, 1);

    auto *bottomRow = new QHBoxLayout();
    bottomRow->addStretch();
    m_startButton = new ElaPushButton(this);
    m_startButton->setFixedHeight(38);
    m_startButton->setMinimumWidth(160);
    connect(m_startButton, &ElaPushButton::clicked, this, &ImageBatchTab::startBatch);
    bottomRow->addWidget(m_startButton);
    root->addLayout(bottomRow);

    retranslateUi();
}

void ImageBatchTab::setEngineMode(int mode)
{
    m_engineMode = mode;
}

void ImageBatchTab::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        m_isDragHover = true;
        event->acceptProposedAction();
        update();
    }
}

void ImageBatchTab::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event)
    m_isDragHover = false;
    update();
}

void ImageBatchTab::dropEvent(QDropEvent *event)
{
    m_isDragHover = false;
    update();

    QStringList collected;
    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl &url : urls) {
        const QString local = url.toLocalFile();
        if (local.isEmpty()) continue;
        const QFileInfo fi(local);
        if (fi.isDir()) {
            QDirIterator it(local, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString file = it.next();
                if (isSupportedImageFile(file)) {
                    collected.append(file);
                }
            }
        } else if (fi.isFile() && isSupportedImageFile(local)) {
            collected.append(local);
        }
    }
    appendPaths(collected);
    event->acceptProposedAction();
}

void ImageBatchTab::paintEvent(QPaintEvent *event)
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

void ImageBatchTab::addFiles()
{
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, trId("image.selectFiles"), QString(),
        QStringLiteral("Image files (*.png *.jpg *.jpeg *.webp *.avif *.heic *.heif *.bmp *.tiff *.tif *.gif);;All files (*)"));
    appendPaths(paths);
}

void ImageBatchTab::appendPaths(const QStringList &paths)
{
    bool changed = false;
    for (const QString &path : paths) {
        if (!path.isEmpty() && !m_inputFiles.contains(path)) {
            m_inputFiles.append(path);
            changed = true;
        }
    }
    if (changed) {
        syncListModel();
    }
}

void ImageBatchTab::removeSelected()
{
    const auto selected = m_fileView->selectionModel()->selectedRows();
    if (selected.isEmpty()) return;

    QList<int> rows;
    rows.reserve(selected.size());
    for (const auto &index : selected) {
        rows.append(index.row());
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : rows) {
        if (row >= 0 && row < m_inputFiles.size()) {
            m_inputFiles.removeAt(row);
        }
    }
    syncListModel();
}

void ImageBatchTab::clearList()
{
    m_inputFiles.clear();
    syncListModel();
}

void ImageBatchTab::browseOutputDir()
{
    const QString dir = QFileDialog::getExistingDirectory(this, trId("image.selectOutputDir"), m_outputDir);
    if (!dir.isEmpty()) {
        m_outputDir = dir;
        m_outputDirEdit->setText(dir);
    }
}

void ImageBatchTab::syncListModel()
{
    QStringList names;
    names.reserve(m_inputFiles.size());
    for (const QString &path : m_inputFiles) {
        names.append(QFileInfo(path).fileName());
    }
    m_fileModel->setStringList(names);
    m_countLabel->setText(trId("image.batch.count").arg(m_inputFiles.size()));
}

void ImageBatchTab::startBatch()
{
    if (!m_queue) return;
    if (m_inputFiles.isEmpty()) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.selectInput"), 3000, this);
        return;
    }

    const QString fmt = m_formatCombo->currentText().toLower();
    const bool magickValid = m_magickLocator && m_magickLocator->isValid();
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

    if (!useMagick && isMagickOnlyBatchFormat(fmt)) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.magickRequired"), 3500, this);
        return;
    }
    if (!useMagick && (!m_locator || !m_builder)) {
        return;
    }

    if (!useMagick && (m_stripExifCheck->isChecked() || m_autoTrimCheck->isChecked() || m_targetSizeSpin->value() > 0)) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.magickRequired"), 3500, this);
    }

    QSet<QString> reservedPaths;
    int enqueued = 0;

    for (const QString &inputPath : m_inputFiles) {
        const QString candidate = OutputNaming::build(
            inputPath, QStringLiteral("{name}.{format}"), fmt, m_outputDir);
        const QString outputPath = OutputNaming::ensureUniquePath(candidate, reservedPaths);
        reservedPaths.insert(outputPath);

        auto *job = new Job();
        job->setType(JobType::ImageOperation);
        job->setInputFiles({inputPath});
        job->setOutputFile(outputPath);
        job->setName(trId("image.job").arg(QFileInfo(inputPath).fileName()));

        if (useMagick) {
            MagickConvertOptions opts;
            opts.inputPath = inputPath;
            opts.outputPath = outputPath;
            opts.outputFormat = fmt;
            opts.resizeW = m_maxWidthSpin->value();
            opts.resizeH = m_maxHeightSpin->value();
            opts.keepAspect = m_keepAspectCheck->isChecked();
            opts.quality = m_qualitySpin->value();
            opts.targetSizeKb = m_targetSizeSpin->value();
            opts.stripMetadata = m_stripExifCheck->isChecked();
            opts.autoTrim = m_autoTrimCheck->isChecked();
            opts.autoOrient = true;
            opts.backgroundColor = QStringLiteral("white");

            job->setEngine(JobEngine::ImageMagick);
            job->setCommand(m_magickLocator->magickPath(), MagickCommandBuilder::buildConvert(opts));
        } else {
            const QString ffmpegFmt = (fmt == QLatin1String("jpg")) ? QStringLiteral("jpeg") : fmt;
            const QStringList args = m_builder->buildImageOperation(
                inputPath, outputPath,
                0, 0, 0, 0,
                m_maxWidthSpin->value(), m_maxHeightSpin->value(),
                0, false, false,
                ffmpegFmt,
                m_qualitySpin->value());
            job->setEngine(JobEngine::FFmpeg);
            job->setCommand(m_locator->ffmpegPath(), args);
        }

        m_queue->addJob(job);
        ++enqueued;
    }

    if (enqueued > 0) {
        ElaMessageBar::success(ElaMessageBarType::TopRight, trId("common.success"),
                               trId("image.notice.enqueued"), 2500, this);
    }
}

void ImageBatchTab::retranslateUi()
{
    m_listHeader->setText(trId("batch.fileList"));
    m_countLabel->setText(trId("image.batch.count").arg(m_inputFiles.size()));
    m_addFilesButton->setText(trId("image.selectFiles"));
    m_removeButton->setText(trId("batch.removeSelected"));
    m_clearButton->setText(trId("image.clearList"));
    m_outputDirCaption->setText(trId("image.batch.outputDir") + QStringLiteral(":"));
    m_outputDirButton->setText(trId("image.selectOutputDir"));
    m_formatCaption->setText(trId("convert.outputFormat") + QStringLiteral(":"));
    m_maxDimCaption->setText(trId("image.batch.maxDim") + QStringLiteral(":"));
    m_keepAspectCheck->setText(trId("image.keepAspect"));
    m_qualityCaption->setText(trId("convert.quality") + QStringLiteral(":"));
    m_targetSizeCaption->setText(trId("image.targetSizeKb") + QStringLiteral(":"));
    m_stripExifCheck->setText(trId("image.stripExif"));
    m_autoTrimCheck->setText(trId("image.autoTrim"));
    m_startButton->setText(trId("image.batch.start"));
}
