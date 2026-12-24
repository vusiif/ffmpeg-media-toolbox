#pragma once

#include <QList>
#include <QPair>
#include <QStringList>
#include <QWidget>

class FFmpegLocator;
class FFmpegCommandBuilder;
class MagickLocator;
class JobQueue;
class QStringListModel;
class ElaListView;
class ElaText;
class ElaPushButton;
class ElaComboBox;
class ElaLineEdit;
class ElaSpinBox;
class ElaCheckBox;

class ImageToolsTab : public QWidget
{
    Q_OBJECT

public:
    explicit ImageToolsTab(FFmpegLocator *locator,
                           FFmpegCommandBuilder *builder,
                           JobQueue *queue,
                           MagickLocator *magickLocator = nullptr,
                           QWidget *parent = nullptr);

    void setEngineMode(int mode);
    void retranslateUi();

private:
    bool ensureMagickAvailable();

    void browseIcoInput();
    void generateIco();

    void addPdfImages();
    void removeSelectedPdfImages();
    void clearPdfImages();
    void syncPdfImageModel();
    void mergeImagesToPdf();

    void browsePdfInput();
    void extractPdfToImages();

    FFmpegLocator *m_locator = nullptr;
    FFmpegCommandBuilder *m_builder = nullptr;
    JobQueue *m_queue = nullptr;
    MagickLocator *m_magickLocator = nullptr;
    int m_engineMode = 0; // 0: Auto, 1: ImageMagick, 2: FFmpeg

    // ICO Generator Card
    ElaText *m_icoTitleLabel = nullptr;
    ElaText *m_icoDescLabel = nullptr;
    ElaText *m_icoInputCaption = nullptr;
    ElaLineEdit *m_icoInputEdit = nullptr;
    ElaPushButton *m_icoBrowseButton = nullptr;
    ElaText *m_icoSizesCaption = nullptr;
    QList<QPair<int, ElaCheckBox *>> m_icoSizeChecks;
    ElaCheckBox *m_icoAutoTrimCheck = nullptr;
    ElaPushButton *m_icoGenerateButton = nullptr;

    // PDF Merge Card section
    QStringList m_pdfInputImages;
    ElaText *m_pdfMergeTitleLabel = nullptr;
    ElaText *m_pdfMergeDescLabel = nullptr;
    ElaListView *m_pdfImageView = nullptr;
    QStringListModel *m_pdfImageModel = nullptr;
    ElaPushButton *m_pdfAddImagesButton = nullptr;
    ElaPushButton *m_pdfRemoveImageButton = nullptr;
    ElaPushButton *m_pdfClearImagesButton = nullptr;
    ElaText *m_pdfMergeDpiCaption = nullptr;
    ElaSpinBox *m_pdfMergeDpiSpin = nullptr;
    ElaText *m_pdfMergeQualityCaption = nullptr;
    ElaSpinBox *m_pdfMergeQualitySpin = nullptr;
    ElaPushButton *m_pdfMergeRunButton = nullptr;

    // PDF Extract Card section
    ElaText *m_pdfExtractTitleLabel = nullptr;
    ElaText *m_pdfExtractDescLabel = nullptr;
    ElaText *m_pdfInputCaption = nullptr;
    ElaLineEdit *m_pdfInputEdit = nullptr;
    ElaPushButton *m_pdfBrowseButton = nullptr;
    ElaText *m_pdfFormatCaption = nullptr;
    ElaComboBox *m_pdfFormatCombo = nullptr;
    ElaText *m_pdfExtractDpiCaption = nullptr;
    ElaSpinBox *m_pdfExtractDpiSpin = nullptr;
    ElaText *m_pdfExtractQualityCaption = nullptr;
    ElaSpinBox *m_pdfExtractQualitySpin = nullptr;
    ElaPushButton *m_pdfExtractRunButton = nullptr;
};
