#include "ImageToolsTab.h"

#include <algorithm>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QStringListModel>
#include <QVBoxLayout>

#include "ElaCheckBox.h"
#include "ElaComboBox.h"
#include "ElaLineEdit.h"
#include "ElaListView.h"
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaScrollArea.h"
#include "ElaScrollPageArea.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "i18n/TrId.h"
#include "jobs/Job.h"
#include "jobs/JobQueue.h"
#include "magick/MagickCommandBuilder.h"
#include "magick/MagickLocator.h"
#include "output/OutputNaming.h"

ImageToolsTab::ImageToolsTab(FFmpegLocator *locator,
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
    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 8, 0, 0);
    outerLayout->setSpacing(0);

    auto *scrollArea = new ElaScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *container = new QWidget(scrollArea);
    auto *body = new QVBoxLayout(container);
    body->setContentsMargins(0, 0, 8, 8);
    body->setSpacing(14);

    // Card 1: Multi-Size ICO Generator
    auto *icoCard = new ElaScrollPageArea(container);
    icoCard->setMinimumHeight(0);
    icoCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *icoLayout = new QVBoxLayout(icoCard);
    icoLayout->setContentsMargins(18, 16, 18, 16);
    icoLayout->setSpacing(10);

    m_icoTitleLabel = new ElaText(QString(), 16, icoCard);
    m_icoTitleLabel->setStyleSheet(QStringLiteral("font-weight: bold;"));
    m_icoDescLabel = new ElaText(QString(), 13, icoCard);
    m_icoDescLabel->setWordWrap(true);
    m_icoDescLabel->setStyleSheet(QStringLiteral("color: #888888;"));
    icoLayout->addWidget(m_icoTitleLabel);
    icoLayout->addWidget(m_icoDescLabel);

    auto *icoForm = new QFormLayout();
    icoForm->setSpacing(10);

    m_icoInputCaption = new ElaText(QString(), 13, icoCard);
    auto *icoInputRow = new QHBoxLayout();
    m_icoInputEdit = new ElaLineEdit(icoCard);
    m_icoInputEdit->setReadOnly(true);
    m_icoBrowseButton = new ElaPushButton(icoCard);
    connect(m_icoBrowseButton, &ElaPushButton::clicked, this, &ImageToolsTab::browseIcoInput);
    icoInputRow->addWidget(m_icoInputEdit, 1);
    icoInputRow->addWidget(m_icoBrowseButton);
    icoForm->addRow(m_icoInputCaption, icoInputRow);

    m_icoSizesCaption = new ElaText(QString(), 13, icoCard);
    auto *sizesRow = new QHBoxLayout();
    for (int sz : {16, 32, 48, 64, 128, 256}) {
        auto *chk = new ElaCheckBox(QStringLiteral("%1").arg(sz), icoCard);
        chk->setChecked(true);
        m_icoSizeChecks.append({sz, chk});
        sizesRow->addWidget(chk);
    }
    sizesRow->addStretch();
    icoForm->addRow(m_icoSizesCaption, sizesRow);

    m_icoAutoTrimCheck = new ElaCheckBox(icoCard);
    icoForm->addRow(QString(), m_icoAutoTrimCheck);
    icoLayout->addLayout(icoForm);

    auto *icoBtnRow = new QHBoxLayout();
    icoBtnRow->addStretch();
    m_icoGenerateButton = new ElaPushButton(icoCard);
    m_icoGenerateButton->setFixedHeight(34);
    m_icoGenerateButton->setMinimumWidth(140);
    connect(m_icoGenerateButton, &ElaPushButton::clicked, this, &ImageToolsTab::generateIco);
    icoBtnRow->addWidget(m_icoGenerateButton);
    icoLayout->addLayout(icoBtnRow);

    body->addWidget(icoCard);

    // Card 2: PDF <-> Images
    auto *pdfCard = new ElaScrollPageArea(container);
    pdfCard->setMinimumHeight(0);
    pdfCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *pdfLayout = new QVBoxLayout(pdfCard);
    pdfLayout->setContentsMargins(18, 16, 18, 16);
    pdfLayout->setSpacing(12);

    // Section A: Merge images to PDF
    m_pdfMergeTitleLabel = new ElaText(QString(), 16, pdfCard);
    m_pdfMergeTitleLabel->setStyleSheet(QStringLiteral("font-weight: bold;"));
    m_pdfMergeDescLabel = new ElaText(QString(), 13, pdfCard);
    m_pdfMergeDescLabel->setWordWrap(true);
    m_pdfMergeDescLabel->setStyleSheet(QStringLiteral("color: #888888;"));
    pdfLayout->addWidget(m_pdfMergeTitleLabel);
    pdfLayout->addWidget(m_pdfMergeDescLabel);

    m_pdfImageView = new ElaListView(pdfCard);
    m_pdfImageView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_pdfImageView->setItemHeight(30);
    m_pdfImageView->setMinimumHeight(110);
    m_pdfImageView->setMaximumHeight(160);
    m_pdfImageView->setIsTransparent(true);
    m_pdfImageModel = new QStringListModel(this);
    m_pdfImageView->setModel(m_pdfImageModel);
    pdfLayout->addWidget(m_pdfImageView);

    auto *mergeControlsRow = new QHBoxLayout();
    m_pdfAddImagesButton = new ElaPushButton(pdfCard);
    m_pdfRemoveImageButton = new ElaPushButton(pdfCard);
    m_pdfClearImagesButton = new ElaPushButton(pdfCard);
    connect(m_pdfAddImagesButton, &ElaPushButton::clicked, this, &ImageToolsTab::addPdfImages);
    connect(m_pdfRemoveImageButton, &ElaPushButton::clicked, this, &ImageToolsTab::removeSelectedPdfImages);
    connect(m_pdfClearImagesButton, &ElaPushButton::clicked, this, &ImageToolsTab::clearPdfImages);
    mergeControlsRow->addWidget(m_pdfAddImagesButton);
    mergeControlsRow->addWidget(m_pdfRemoveImageButton);
    mergeControlsRow->addWidget(m_pdfClearImagesButton);
    mergeControlsRow->addStretch();
    m_pdfMergeDpiCaption = new ElaText(QString(), 13, pdfCard);
    m_pdfMergeDpiSpin = new ElaSpinBox(pdfCard);
    m_pdfMergeDpiSpin->setRange(72, 600);
    m_pdfMergeDpiSpin->setValue(150);
    m_pdfMergeQualityCaption = new ElaText(QString(), 13, pdfCard);
    m_pdfMergeQualitySpin = new ElaSpinBox(pdfCard);
    m_pdfMergeQualitySpin->setRange(1, 100);
    m_pdfMergeQualitySpin->setValue(90);
    mergeControlsRow->addWidget(m_pdfMergeDpiCaption);
    mergeControlsRow->addWidget(m_pdfMergeDpiSpin);
    mergeControlsRow->addWidget(m_pdfMergeQualityCaption);
    mergeControlsRow->addWidget(m_pdfMergeQualitySpin);
    pdfLayout->addLayout(mergeControlsRow);

    auto *mergeBtnRow = new QHBoxLayout();
    mergeBtnRow->addStretch();
    m_pdfMergeRunButton = new ElaPushButton(pdfCard);
    m_pdfMergeRunButton->setFixedHeight(34);
    m_pdfMergeRunButton->setMinimumWidth(140);
    connect(m_pdfMergeRunButton, &ElaPushButton::clicked, this, &ImageToolsTab::mergeImagesToPdf);
    mergeBtnRow->addWidget(m_pdfMergeRunButton);
    pdfLayout->addLayout(mergeBtnRow);

    auto *divider = new QFrame(pdfCard);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);
    pdfLayout->addWidget(divider);

    // Section B: Extract PDF to images
    m_pdfExtractTitleLabel = new ElaText(QString(), 16, pdfCard);
    m_pdfExtractTitleLabel->setStyleSheet(QStringLiteral("font-weight: bold;"));
    m_pdfExtractDescLabel = new ElaText(QString(), 13, pdfCard);
    m_pdfExtractDescLabel->setWordWrap(true);
    m_pdfExtractDescLabel->setStyleSheet(QStringLiteral("color: #888888;"));
    pdfLayout->addWidget(m_pdfExtractTitleLabel);
    pdfLayout->addWidget(m_pdfExtractDescLabel);

    auto *extractForm = new QFormLayout();
    extractForm->setSpacing(10);

    m_pdfInputCaption = new ElaText(QString(), 13, pdfCard);
    auto *pdfInputRow = new QHBoxLayout();
    m_pdfInputEdit = new ElaLineEdit(pdfCard);
    m_pdfInputEdit->setReadOnly(true);
    m_pdfBrowseButton = new ElaPushButton(pdfCard);
    connect(m_pdfBrowseButton, &ElaPushButton::clicked, this, &ImageToolsTab::browsePdfInput);
    pdfInputRow->addWidget(m_pdfInputEdit, 1);
    pdfInputRow->addWidget(m_pdfBrowseButton);
    extractForm->addRow(m_pdfInputCaption, pdfInputRow);

    auto *extractOptsRow = new QHBoxLayout();
    m_pdfFormatCaption = new ElaText(QString(), 13, pdfCard);
    m_pdfFormatCombo = new ElaComboBox(pdfCard);
    m_pdfFormatCombo->addItems({
        QStringLiteral("png"),
        QStringLiteral("jpg"),
        QStringLiteral("webp")
    });
    m_pdfExtractDpiCaption = new ElaText(QString(), 13, pdfCard);
    m_pdfExtractDpiSpin = new ElaSpinBox(pdfCard);
    m_pdfExtractDpiSpin->setRange(72, 600);
    m_pdfExtractDpiSpin->setValue(150);
    m_pdfExtractQualityCaption = new ElaText(QString(), 13, pdfCard);
    m_pdfExtractQualitySpin = new ElaSpinBox(pdfCard);
    m_pdfExtractQualitySpin->setRange(1, 100);
    m_pdfExtractQualitySpin->setValue(90);
    extractOptsRow->addWidget(m_pdfFormatCaption);
    extractOptsRow->addWidget(m_pdfFormatCombo);
    extractOptsRow->addWidget(m_pdfExtractDpiCaption);
    extractOptsRow->addWidget(m_pdfExtractDpiSpin);
    extractOptsRow->addWidget(m_pdfExtractQualityCaption);
    extractOptsRow->addWidget(m_pdfExtractQualitySpin);
    extractOptsRow->addStretch();
    extractForm->addRow(QString(), extractOptsRow);
    pdfLayout->addLayout(extractForm);

    auto *extractBtnRow = new QHBoxLayout();
    extractBtnRow->addStretch();
    m_pdfExtractRunButton = new ElaPushButton(pdfCard);
    m_pdfExtractRunButton->setFixedHeight(34);
    m_pdfExtractRunButton->setMinimumWidth(140);
    connect(m_pdfExtractRunButton, &ElaPushButton::clicked, this, &ImageToolsTab::extractPdfToImages);
    extractBtnRow->addWidget(m_pdfExtractRunButton);
    pdfLayout->addLayout(extractBtnRow);

    body->addWidget(pdfCard);
    body->addStretch();

    scrollArea->setWidget(container);
    outerLayout->addWidget(scrollArea, 1);

    retranslateUi();
}

void ImageToolsTab::setEngineMode(int mode)
{
    m_engineMode = mode;
}

bool ImageToolsTab::ensureMagickAvailable()
{
    const bool magickValid = m_magickLocator && m_magickLocator->isValid();
    if (m_engineMode == 2 || !magickValid) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.magickRequired"), 3500, this);
        return false;
    }
    return true;
}

void ImageToolsTab::browseIcoInput()
{
    const QString path = QFileDialog::getOpenFileName(
        this, trId("image.tools.icoTitle"), QString(),
        QStringLiteral("Image files (*.png *.svg *.webp *.jpg *.jpeg *.bmp *.tiff);;All files (*)"));
    if (!path.isEmpty()) {
        m_icoInputEdit->setText(path);
    }
}

void ImageToolsTab::generateIco()
{
    if (!m_queue) return;
    if (!ensureMagickAvailable()) return;

    const QString inputPath = m_icoInputEdit->text().trimmed();
    if (inputPath.isEmpty()) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.selectInput"), 3000, this);
        return;
    }

    QList<int> sizes;
    for (const auto &pair : m_icoSizeChecks) {
        if (pair.second->isChecked()) {
            sizes.append(pair.first);
        }
    }
    if (sizes.isEmpty()) {
        sizes = {16, 32, 48, 64, 128, 256};
    }

    const QString outputPath = OutputNaming::ensureUniquePath(
        OutputNaming::build(inputPath, QStringLiteral("{name}.ico"), QStringLiteral("ico")));

    MagickIconOptions opts;
    opts.inputPath = inputPath;
    opts.outputPath = outputPath;
    opts.sizes = sizes;
    opts.autoTrim = m_icoAutoTrimCheck->isChecked();

    auto *job = new Job();
    job->setEngine(JobEngine::ImageMagick);
    job->setType(JobType::ImageOperation);
    job->setInputFiles({inputPath});
    job->setOutputFile(outputPath);
    job->setName(trId("image.job").arg(QFileInfo(inputPath).fileName()));
    job->setCommand(m_magickLocator->magickPath(), MagickCommandBuilder::buildMultiSizeIco(opts));
    m_queue->addJob(job);

    ElaMessageBar::success(ElaMessageBarType::TopRight, trId("common.success"),
                           trId("image.notice.enqueued"), 2500, this);
}

void ImageToolsTab::addPdfImages()
{
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, trId("image.selectFiles"), QString(),
        QStringLiteral("Image files (*.png *.jpg *.jpeg *.webp *.avif *.heic *.bmp *.tiff *.tif);;All files (*)"));
    bool changed = false;
    for (const QString &path : paths) {
        if (!path.isEmpty() && !m_pdfInputImages.contains(path)) {
            m_pdfInputImages.append(path);
            changed = true;
        }
    }
    if (changed) {
        syncPdfImageModel();
    }
}

void ImageToolsTab::removeSelectedPdfImages()
{
    const auto selected = m_pdfImageView->selectionModel()->selectedRows();
    if (selected.isEmpty()) return;

    QList<int> rows;
    rows.reserve(selected.size());
    for (const auto &index : selected) {
        rows.append(index.row());
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : rows) {
        if (row >= 0 && row < m_pdfInputImages.size()) {
            m_pdfInputImages.removeAt(row);
        }
    }
    syncPdfImageModel();
}

void ImageToolsTab::clearPdfImages()
{
    m_pdfInputImages.clear();
    syncPdfImageModel();
}

void ImageToolsTab::syncPdfImageModel()
{
    QStringList names;
    names.reserve(m_pdfInputImages.size());
    for (const QString &path : m_pdfInputImages) {
        names.append(QFileInfo(path).fileName());
    }
    m_pdfImageModel->setStringList(names);
}

void ImageToolsTab::mergeImagesToPdf()
{
    if (!m_queue) return;
    if (!ensureMagickAvailable()) return;

    if (m_pdfInputImages.isEmpty()) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.selectInput"), 3000, this);
        return;
    }

    const QString outputPath = OutputNaming::ensureUniquePath(
        OutputNaming::build(m_pdfInputImages.first(), QStringLiteral("{name}_merged.pdf"), QStringLiteral("pdf")));

    MagickImagesToPdfOptions opts;
    opts.inputPaths = m_pdfInputImages;
    opts.outputPath = outputPath;
    opts.dpi = m_pdfMergeDpiSpin->value();
    opts.quality = m_pdfMergeQualitySpin->value();

    auto *job = new Job();
    job->setEngine(JobEngine::ImageMagick);
    job->setType(JobType::ImageOperation);
    job->setInputFiles(m_pdfInputImages);
    job->setOutputFile(outputPath);
    job->setName(trId("image.job").arg(QFileInfo(outputPath).fileName()));
    job->setCommand(m_magickLocator->magickPath(), MagickCommandBuilder::buildImagesToPdf(opts));
    m_queue->addJob(job);

    ElaMessageBar::success(ElaMessageBarType::TopRight, trId("common.success"),
                           trId("image.notice.enqueued"), 2500, this);
}

void ImageToolsTab::browsePdfInput()
{
    const QString path = QFileDialog::getOpenFileName(
        this, trId("image.tools.selectPdf"), QString(),
        QStringLiteral("PDF files (*.pdf);;All files (*)"));
    if (!path.isEmpty()) {
        m_pdfInputEdit->setText(path);
    }
}

void ImageToolsTab::extractPdfToImages()
{
    if (!m_queue) return;
    if (!ensureMagickAvailable()) return;

    const QString inputPdf = m_pdfInputEdit->text().trimmed();
    if (inputPdf.isEmpty()) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, trId("common.warning"),
                               trId("image.notice.selectInput"), 3000, this);
        return;
    }

    const QFileInfo fi(inputPdf);
    const QString ext = m_pdfFormatCombo->currentText().toLower();
    const QString outDir = fi.absolutePath();
    const QString outputPattern = QDir(outDir).filePath(
        QStringLiteral("%1_page_%03d.%2").arg(fi.completeBaseName(), ext));

    MagickPdfToImagesOptions opts;
    opts.inputPdfPath = inputPdf;
    opts.outputPattern = outputPattern;
    opts.dpi = m_pdfExtractDpiSpin->value();
    opts.quality = m_pdfExtractQualitySpin->value();

    auto *job = new Job();
    job->setEngine(JobEngine::ImageMagick);
    job->setType(JobType::ImageOperation);
    job->setInputFiles({inputPdf});
    job->setOutputFile(outDir);
    job->setName(trId("image.job").arg(fi.fileName()));
    job->setCommand(m_magickLocator->magickPath(), MagickCommandBuilder::buildPdfToImages(opts));
    m_queue->addJob(job);

    ElaMessageBar::success(ElaMessageBarType::TopRight, trId("common.success"),
                           trId("image.notice.enqueued"), 2500, this);
}

void ImageToolsTab::retranslateUi()
{
    m_icoTitleLabel->setText(trId("image.tools.icoTitle"));
    m_icoDescLabel->setText(trId("image.tools.icoDesc"));
    m_icoInputCaption->setText(trId("common.source") + QStringLiteral(":"));
    m_icoBrowseButton->setText(trId("common.browse"));
    m_icoSizesCaption->setText(trId("image.tools.icoSizes") + QStringLiteral(":"));
    m_icoAutoTrimCheck->setText(trId("image.autoTrim"));
    m_icoGenerateButton->setText(trId("image.tools.icoGenerate"));

    m_pdfMergeTitleLabel->setText(trId("image.tools.pdfMergeTitle"));
    m_pdfMergeDescLabel->setText(trId("image.tools.pdfMergeDesc"));
    m_pdfAddImagesButton->setText(trId("image.selectFiles"));
    m_pdfRemoveImageButton->setText(trId("batch.removeSelected"));
    m_pdfClearImagesButton->setText(trId("image.clearList"));
    m_pdfMergeDpiCaption->setText(trId("image.tools.dpi") + QStringLiteral(":"));
    m_pdfMergeQualityCaption->setText(trId("convert.quality") + QStringLiteral(":"));
    m_pdfMergeRunButton->setText(trId("image.tools.pdfMergeRun"));

    m_pdfExtractTitleLabel->setText(trId("image.tools.pdfExtractTitle"));
    m_pdfExtractDescLabel->setText(trId("image.tools.pdfExtractDesc"));
    m_pdfInputCaption->setText(trId("common.source") + QStringLiteral(":"));
    m_pdfBrowseButton->setText(trId("image.tools.selectPdf"));
    m_pdfFormatCaption->setText(trId("image.tools.pdfFormat") + QStringLiteral(":"));
    m_pdfExtractDpiCaption->setText(trId("image.tools.dpi") + QStringLiteral(":"));
    m_pdfExtractQualityCaption->setText(trId("convert.quality") + QStringLiteral(":"));
    m_pdfExtractRunButton->setText(trId("image.tools.pdfExtractRun"));
}
