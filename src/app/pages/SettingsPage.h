#pragma once

#include <QWidget>

class FFmpegLocator;
class FFmpegCapabilities;
class RecentFiles;
class JobQueue;
class LanguageManager;
class MagickLocator;
class ElaText;
class ElaPushButton;
class ElaComboBox;
class ElaCheckBox;
class ElaScrollPageArea;

class SettingsPage : public QWidget
{
    Q_OBJECT

public:
    explicit SettingsPage(FFmpegLocator *locator, FFmpegCapabilities *caps,
                          RecentFiles *recentFiles, JobQueue *jobQueue,
                          LanguageManager *languageManager,
                          MagickLocator *magickLocator = nullptr,
                          QWidget *parent = nullptr);

    void retranslateUi();

private:
    void refresh();

    FFmpegLocator *m_locator;
    FFmpegCapabilities *m_caps;
    RecentFiles *m_recentFiles;
    JobQueue *m_jobQueue;
    LanguageManager *m_languageManager;
    MagickLocator *m_magickLocator = nullptr;

    ElaText *m_titleLabel = nullptr;

    // Engine Card
    ElaScrollPageArea *m_engineCard = nullptr;
    ElaText *m_engineCardTitle = nullptr;
    ElaText *m_statusCaption = nullptr;
    ElaText *m_statusValue = nullptr;
    ElaText *m_ffmpegPathCaption = nullptr;
    ElaText *m_ffmpegPathValue = nullptr;
    ElaText *m_ffprobePathCaption = nullptr;
    ElaText *m_ffprobePathValue = nullptr;
    ElaText *m_versionCaption = nullptr;
    ElaText *m_versionValue = nullptr;
    ElaText *m_capsCaption = nullptr;
    ElaText *m_capsValue = nullptr;
    ElaPushButton *m_rescanButton = nullptr;

    // ImageMagick Engine Card
    ElaScrollPageArea *m_magickCard = nullptr;
    ElaText *m_magickCardTitle = nullptr;
    ElaText *m_magickStatusCaption = nullptr;
    ElaText *m_magickStatusValue = nullptr;
    ElaText *m_magickPathCaption = nullptr;
    ElaText *m_magickPathValue = nullptr;
    ElaText *m_magickVersionCaption = nullptr;
    ElaText *m_magickVersionValue = nullptr;
    ElaPushButton *m_magickBrowseButton = nullptr;
    ElaPushButton *m_magickResetButton = nullptr;

    // Preferences Card
    ElaScrollPageArea *m_prefsCard = nullptr;
    ElaText *m_prefsCardTitle = nullptr;
    ElaText *m_languageCaption = nullptr;
    ElaComboBox *m_languageCombo = nullptr;
    ElaText *m_concurrencyCaption = nullptr;
    ElaComboBox *m_concurrencyCombo = nullptr;
    ElaText *m_notifyCaption = nullptr;
    ElaCheckBox *m_notifyCheck = nullptr;
    ElaText *m_minimizeToTrayCaption = nullptr;
    ElaCheckBox *m_minimizeToTrayCheck = nullptr;
    ElaText *m_historyCaption = nullptr;
    ElaPushButton *m_clearHistoryButton = nullptr;
};
