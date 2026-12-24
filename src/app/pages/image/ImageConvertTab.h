#pragma once

#include <QFutureWatcher>
#include <QImage>
#include <QPointer>
#include <QWidget>

class FFmpegLocator;
class FFmpegCommandBuilder;
class MagickLocator;
class JobQueue;
class QLabel;
class ElaText;
class ElaPushButton;
class ElaComboBox;
class ElaSpinBox;
class ElaCheckBox;

class ImageConvertTab : public QWidget
{
    Q_OBJECT

public:
    explicit ImageConvertTab(FFmpegLocator *locator,
                             FFmpegCommandBuilder *builder,
                             JobQueue *queue,
                             MagickLocator *magickLocator = nullptr,
                             QWidget *parent = nullptr);
    ~ImageConvertTab() override;

    void setEngineMode(int mode);
    void retranslateUi();

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void browseInput();
    void loadInputFile(const QString &path);
    void startPreview();
    void addToQueue();

    FFmpegLocator *m_locator = nullptr;
    FFmpegCommandBuilder *m_builder = nullptr;
    JobQueue *m_queue = nullptr;
    MagickLocator *m_magickLocator = nullptr;
    int m_engineMode = 0; // 0: Auto, 1: ImageMagick, 2: FFmpeg

    QString m_inputFile;
    quint64 m_previewGen = 0;
    QPointer<QFutureWatcher<QImage>> m_previewWatcher;
    bool m_isDragHover = false;

    ElaPushButton *m_browseButton = nullptr;
    QLabel *m_previewLabel = nullptr;
    ElaText *m_fileLabel = nullptr;
    ElaText *m_dropHintLabel = nullptr;

    ElaText *m_formatCaption = nullptr;
    ElaComboBox *m_formatCombo = nullptr;
    ElaText *m_cropCaption = nullptr;
    ElaSpinBox *m_cropX = nullptr;
    ElaSpinBox *m_cropY = nullptr;
    ElaSpinBox *m_cropW = nullptr;
    ElaSpinBox *m_cropH = nullptr;
    ElaText *m_resizeCaption = nullptr;
    ElaSpinBox *m_resizeW = nullptr;
    ElaSpinBox *m_resizeH = nullptr;
    ElaCheckBox *m_keepAspectCheck = nullptr;
    ElaText *m_rotateCaption = nullptr;
    ElaComboBox *m_rotateCombo = nullptr;
    ElaText *m_flipCaption = nullptr;
    ElaCheckBox *m_flipH = nullptr;
    ElaCheckBox *m_flipV = nullptr;
    ElaText *m_qualityCaption = nullptr;
    ElaSpinBox *m_qualitySpin = nullptr;
    ElaText *m_targetSizeCaption = nullptr;
    ElaSpinBox *m_targetSizeSpin = nullptr;
    ElaText *m_backgroundCaption = nullptr;
    ElaComboBox *m_backgroundCombo = nullptr;
    ElaCheckBox *m_stripExifCheck = nullptr;
    ElaCheckBox *m_autoTrimCheck = nullptr;
    ElaCheckBox *m_autoOrientCheck = nullptr;
    ElaPushButton *m_addButton = nullptr;
};
