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
class ElaLineEdit;
class ElaSpinBox;
class ElaDoubleSpinBox;
class ElaCheckBox;

class ImageEffectsTab : public QWidget
{
    Q_OBJECT

public:
    explicit ImageEffectsTab(FFmpegLocator *locator,
                             FFmpegCommandBuilder *builder,
                             JobQueue *queue,
                             MagickLocator *magickLocator = nullptr,
                             QWidget *parent = nullptr);
    ~ImageEffectsTab() override;

    void setEngineMode(int mode);
    void retranslateUi();

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void browseInput();
    void browseWatermarkImage();
    void loadInputFile(const QString &path);
    void startPreview();
    void applyEffects();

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

    ElaText *m_wmTextCaption = nullptr;
    ElaLineEdit *m_wmTextEdit = nullptr;
    ElaText *m_wmImageCaption = nullptr;
    ElaLineEdit *m_wmImageEdit = nullptr;
    ElaPushButton *m_wmImageBrowseButton = nullptr;
    ElaText *m_wmPosCaption = nullptr;
    ElaComboBox *m_wmPosCombo = nullptr;
    ElaText *m_wmOpacityCaption = nullptr;
    ElaSpinBox *m_wmOpacitySpin = nullptr;
    ElaText *m_roundedCaption = nullptr;
    ElaSpinBox *m_roundedSpin = nullptr;
    ElaText *m_borderWidthCaption = nullptr;
    ElaSpinBox *m_borderWidthSpin = nullptr;
    ElaText *m_borderColorCaption = nullptr;
    ElaComboBox *m_borderColorCombo = nullptr;
    ElaText *m_brightnessCaption = nullptr;
    ElaSpinBox *m_brightnessSpin = nullptr;
    ElaText *m_saturationCaption = nullptr;
    ElaSpinBox *m_saturationSpin = nullptr;
    ElaText *m_sharpenCaption = nullptr;
    ElaDoubleSpinBox *m_sharpenSpin = nullptr;
    ElaCheckBox *m_grayscaleCheck = nullptr;
    ElaCheckBox *m_autoLevelCheck = nullptr;
    ElaText *m_formatCaption = nullptr;
    ElaComboBox *m_formatCombo = nullptr;
    ElaText *m_qualityCaption = nullptr;
    ElaSpinBox *m_qualitySpin = nullptr;
    ElaPushButton *m_applyButton = nullptr;
};
