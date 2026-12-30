#pragma once

#include "ElaWindow.h"

class FFmpegLocator;
class FFmpegCapabilities;
class FFmpegCommandBuilder;
class MediaProbeService;
class RecentFiles;
class JobQueue;
class QCloseEvent;
class QSystemTrayIcon;
class QMenu;
class QAction;
class LanguageManager;
class HomePage;
class ConvertPage;
class ImagePage;
class JoinPage;
class SynergyPage;
class BatchPage;
class QueuePage;
class SettingsPage;
class VideoPage;
class AudioPage;
class RepairPage;
class UntruncLocator;
class MagickLocator;

class MainWindow : public ElaWindow
{
    Q_OBJECT

public:
    explicit MainWindow(LanguageManager *languageManager, QWidget *parent = nullptr);
    ~MainWindow() override;

private:
    void initPages();
    void initTrayIcon();
    void retranslateUi();
    bool confirmAndQuit();
    void showNotification(const QString &title, const QString &message, bool isError = false);

protected:
    void closeEvent(QCloseEvent *event) override;

    FFmpegLocator *m_ffmpegLocator = nullptr;
    FFmpegCapabilities *m_ffmpegCaps = nullptr;
    FFmpegCommandBuilder *m_commandBuilder = nullptr;
    MediaProbeService *m_mediaProbe = nullptr;
    RecentFiles *m_recentFiles = nullptr;
    JobQueue *m_jobQueue = nullptr;
    LanguageManager *m_languageManager = nullptr;
    UntruncLocator *m_untruncLocator = nullptr;
    MagickLocator *m_magickLocator = nullptr;

    HomePage *m_homePage = nullptr;
    ConvertPage *m_convertPage = nullptr;
    ImagePage *m_imagePage = nullptr;
    JoinPage *m_joinPage = nullptr;
    SynergyPage *m_synergyPage = nullptr;
    BatchPage *m_batchPage = nullptr;
    QueuePage *m_queuePage = nullptr;
    SettingsPage *m_settingsPage = nullptr;
    VideoPage *m_videoPage = nullptr;
    AudioPage *m_audioPage = nullptr;
    RepairPage *m_repairPage = nullptr;

    QSystemTrayIcon *m_trayIcon = nullptr;
    QMenu *m_trayMenu = nullptr;
    QAction *m_showAction = nullptr;
    QAction *m_queueAction = nullptr;
    QAction *m_quitAction = nullptr;

    QString m_settingsKey;
};
