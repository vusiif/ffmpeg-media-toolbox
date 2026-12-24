#pragma once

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

class ImageBatchTab : public QWidget
{
    Q_OBJECT

public:
    explicit ImageBatchTab(FFmpegLocator *locator,
                           FFmpegCommandBuilder *builder,
                           JobQueue *queue,
                           MagickLocator *magickLocator = nullptr,
                           QWidget *parent = nullptr);

    void setEngineMode(int mode);
    void retranslateUi();

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void addFiles();
    void appendPaths(const QStringList &paths);
    void removeSelected();
    void clearList();
    void browseOutputDir();
    void syncListModel();
    void startBatch();

    FFmpegLocator *m_locator = nullptr;
    FFmpegCommandBuilder *m_builder = nullptr;
    JobQueue *m_queue = nullptr;
    MagickLocator *m_magickLocator = nullptr;
    int m_engineMode = 0; // 0: Auto, 1: ImageMagick, 2: FFmpeg

    QStringList m_inputFiles;
    QString m_outputDir;
    bool m_isDragHover = false;

    ElaText *m_listHeader = nullptr;
    ElaText *m_countLabel = nullptr;
    ElaListView *m_fileView = nullptr;
    QStringListModel *m_fileModel = nullptr;
    ElaPushButton *m_addFilesButton = nullptr;
    ElaPushButton *m_removeButton = nullptr;
    ElaPushButton *m_clearButton = nullptr;

    ElaText *m_outputDirCaption = nullptr;
    ElaLineEdit *m_outputDirEdit = nullptr;
    ElaPushButton *m_outputDirButton = nullptr;
    ElaText *m_formatCaption = nullptr;
    ElaComboBox *m_formatCombo = nullptr;
    ElaText *m_maxDimCaption = nullptr;
    ElaSpinBox *m_maxWidthSpin = nullptr;
    ElaSpinBox *m_maxHeightSpin = nullptr;
    ElaCheckBox *m_keepAspectCheck = nullptr;
    ElaText *m_qualityCaption = nullptr;
    ElaSpinBox *m_qualitySpin = nullptr;
    ElaText *m_targetSizeCaption = nullptr;
    ElaSpinBox *m_targetSizeSpin = nullptr;
    ElaCheckBox *m_stripExifCheck = nullptr;
    ElaCheckBox *m_autoTrimCheck = nullptr;
    ElaPushButton *m_startButton = nullptr;
};
