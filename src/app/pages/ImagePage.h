#pragma once

#include <QWidget>

class FFmpegLocator;
class FFmpegCommandBuilder;
class MagickLocator;
class JobQueue;
class QStackedWidget;
class ElaPivot;
class ElaText;
class ElaComboBox;

class ImageConvertTab;
class ImageBatchTab;
class ImageEffectsTab;
class ImageToolsTab;

class ImagePage : public QWidget
{
    Q_OBJECT

public:
    explicit ImagePage(FFmpegLocator *locator,
                       FFmpegCommandBuilder *builder,
                       JobQueue *queue,
                       MagickLocator *magickLocator = nullptr,
                       QWidget *parent = nullptr);
    ~ImagePage() override = default;

    void retranslateUi();

private:
    void updateMagickStatus();
    void onEngineChanged(int index);

    FFmpegLocator *m_locator = nullptr;
    FFmpegCommandBuilder *m_builder = nullptr;
    JobQueue *m_queue = nullptr;
    MagickLocator *m_magickLocator = nullptr;

    ElaText *m_titleLabel = nullptr;
    ElaText *m_engineCaption = nullptr;
    ElaComboBox *m_engineCombo = nullptr;
    ElaText *m_statusPill = nullptr;

    ElaPivot *m_pivot = nullptr;
    QStackedWidget *m_stackedWidget = nullptr;
    QString m_convertTabTitle;
    QString m_batchTabTitle;
    QString m_effectsTabTitle;
    QString m_toolsTabTitle;

    ImageConvertTab *m_convertTab = nullptr;
    ImageBatchTab *m_batchTab = nullptr;
    ImageEffectsTab *m_effectsTab = nullptr;
    ImageToolsTab *m_toolsTab = nullptr;
};
