#include "SettingsPage.h"

#include "i18n/TrId.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>

#include "ElaCheckBox.h"
#include "ElaComboBox.h"
#include "ElaPushButton.h"
#include "ElaScrollArea.h"
#include "ElaScrollPageArea.h"
#include "ElaText.h"
#include "app/AppSettings.h"
#include "app/RecentFiles.h"
#include "ffmpeg/FFmpegCapabilities.h"
#include "ffmpeg/FFmpegLocator.h"
#include "i18n/LanguageManager.h"
#include "jobs/JobQueue.h"
#include "magick/MagickLocator.h"

#include <QFileDialog>
#include <QSettings>

SettingsPage::SettingsPage(FFmpegLocator *locator, FFmpegCapabilities *caps,
                           RecentFiles *recentFiles, JobQueue *jobQueue,
                           LanguageManager *languageManager,
                           MagickLocator *magickLocator,
                           QWidget *parent)
    : QWidget(parent)
    , m_locator(locator)
    , m_caps(caps)
    , m_recentFiles(recentFiles)
    , m_jobQueue(jobQueue)
    , m_languageManager(languageManager)
    , m_magickLocator(magickLocator)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(30, 24, 30, 24);
    root->setSpacing(16);

    m_titleLabel = new ElaText(QString(), 13, this);
    m_titleLabel->setTextPixelSize(28);
    root->addWidget(m_titleLabel);

    auto *scrollArea = new ElaScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setIsGrabGesture(false);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setFrameShape(QFrame::NoFrame);

    auto *container = new QWidget(scrollArea);
    container->setStyleSheet(QStringLiteral("background-color: transparent;"));
    auto *containerLayout = new QVBoxLayout(container);
    containerLayout->setContentsMargins(0, 0, 16, 0);
    containerLayout->setSpacing(16);

    // Card 1: FFmpeg Engine Environment
    m_engineCard = new ElaScrollPageArea(container);
    m_engineCard->setMinimumHeight(0);
    m_engineCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *engineLayout = new QVBoxLayout(m_engineCard);
    engineLayout->setContentsMargins(18, 16, 18, 16);
    engineLayout->setSpacing(14);

    auto *engineHeaderLayout = new QHBoxLayout();
    m_engineCardTitle = new ElaText(QString(), 15, m_engineCard);
    m_engineCardTitle->setStyleSheet(QStringLiteral("font-weight: bold;"));
    m_rescanButton = new ElaPushButton(m_engineCard);
    m_rescanButton->setFixedHeight(32);
    connect(m_rescanButton, &ElaPushButton::clicked, this, [this]() {
        m_locator->autoDetect();
        if (m_magickLocator) {
            m_magickLocator->autoDetectAsync();
        }
        refresh();
    });
    engineHeaderLayout->addWidget(m_engineCardTitle);
    engineHeaderLayout->addStretch();
    engineHeaderLayout->addWidget(m_rescanButton);
    engineLayout->addLayout(engineHeaderLayout);

    auto *engineForm = new QFormLayout();
    engineForm->setSpacing(12);

    m_statusCaption = new ElaText(QString(), 13, m_engineCard);
    m_statusValue = new ElaText(QString(), 13, m_engineCard);
    m_statusValue->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_ffmpegPathCaption = new ElaText(QString(), 13, m_engineCard);
    m_ffmpegPathValue = new ElaText(QString(), 13, m_engineCard);
    m_ffmpegPathValue->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_ffmpegPathValue->setWordWrap(true);

    m_ffprobePathCaption = new ElaText(QString(), 13, m_engineCard);
    m_ffprobePathValue = new ElaText(QString(), 13, m_engineCard);
    m_ffprobePathValue->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_ffprobePathValue->setWordWrap(true);

    m_versionCaption = new ElaText(QString(), 13, m_engineCard);
    m_versionValue = new ElaText(QString(), 13, m_engineCard);
    m_versionValue->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_capsCaption = new ElaText(QString(), 13, m_engineCard);
    m_capsValue = new ElaText(QString(), 13, m_engineCard);
    m_capsValue->setWordWrap(true);
    m_capsValue->setTextInteractionFlags(Qt::TextSelectableByMouse);

    engineForm->addRow(m_statusCaption, m_statusValue);
    engineForm->addRow(m_ffmpegPathCaption, m_ffmpegPathValue);
    engineForm->addRow(m_ffprobePathCaption, m_ffprobePathValue);
    engineForm->addRow(m_versionCaption, m_versionValue);
    engineForm->addRow(m_capsCaption, m_capsValue);
    engineLayout->addLayout(engineForm);

    containerLayout->addWidget(m_engineCard);

    connect(m_locator, &FFmpegLocator::pathsChanged, this, &SettingsPage::refresh);
    connect(m_caps, &FFmpegCapabilities::capabilitiesChanged, this, &SettingsPage::refresh);

    // Card 2: ImageMagick Engine
    m_magickCard = new ElaScrollPageArea(container);
    m_magickCard->setMinimumHeight(0);
    m_magickCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *magickLayout = new QVBoxLayout(m_magickCard);
    magickLayout->setContentsMargins(18, 16, 18, 16);
    magickLayout->setSpacing(14);

    auto *magickHeaderLayout = new QHBoxLayout();
    m_magickCardTitle = new ElaText(QString(), 15, m_magickCard);
    m_magickCardTitle->setStyleSheet(QStringLiteral("font-weight: bold;"));
    m_magickBrowseButton = new ElaPushButton(m_magickCard);
    m_magickBrowseButton->setFixedHeight(32);
    m_magickResetButton = new ElaPushButton(m_magickCard);
    m_magickResetButton->setFixedHeight(32);
    m_magickBrowseButton->setEnabled(m_magickLocator != nullptr);
    m_magickResetButton->setEnabled(m_magickLocator != nullptr);

    connect(m_magickBrowseButton, &ElaPushButton::clicked, this, [this]() {
        if (!m_magickLocator) {
            return;
        }
        const QString filter =
#ifdef Q_OS_WIN
            QStringLiteral("ImageMagick (magick.exe);;Executables (*.exe);;All Files (*)");
#else
            QStringLiteral("ImageMagick (magick);;All Files (*)");
#endif
        const QString path = QFileDialog::getOpenFileName(
            this, trId("settings.magick.browse"), m_magickLocator->magickPath(), filter);
        if (!path.isEmpty()) {
            m_magickLocator->setCustomPath(path);
        }
    });
    connect(m_magickResetButton, &ElaPushButton::clicked, this, [this]() {
        if (m_magickLocator) {
            m_magickLocator->resetToAutoDetect();
        }
    });

    magickHeaderLayout->addWidget(m_magickCardTitle);
    magickHeaderLayout->addStretch();
    magickHeaderLayout->addWidget(m_magickBrowseButton);
    magickHeaderLayout->addWidget(m_magickResetButton);
    magickLayout->addLayout(magickHeaderLayout);

    auto *magickForm = new QFormLayout();
    magickForm->setSpacing(12);

    m_magickStatusCaption = new ElaText(QString(), 13, m_magickCard);
    m_magickStatusValue = new ElaText(QString(), 13, m_magickCard);
    m_magickStatusValue->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_magickPathCaption = new ElaText(QString(), 13, m_magickCard);
    m_magickPathValue = new ElaText(QString(), 13, m_magickCard);
    m_magickPathValue->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_magickPathValue->setWordWrap(true);

    m_magickVersionCaption = new ElaText(QString(), 13, m_magickCard);
    m_magickVersionValue = new ElaText(QString(), 13, m_magickCard);
    m_magickVersionValue->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_magickVersionValue->setWordWrap(true);

    magickForm->addRow(m_magickStatusCaption, m_magickStatusValue);
    magickForm->addRow(m_magickPathCaption, m_magickPathValue);
    magickForm->addRow(m_magickVersionCaption, m_magickVersionValue);
    magickLayout->addLayout(magickForm);

    containerLayout->addWidget(m_magickCard);

    if (m_magickLocator) {
        connect(m_magickLocator, &MagickLocator::pathsChanged, this, &SettingsPage::refresh);
        connect(m_magickLocator, &MagickLocator::detectionFinished, this, [this](bool) {
            refresh();
        });
    }

    // Card 3: Preferences
    m_prefsCard = new ElaScrollPageArea(container);
    m_prefsCard->setMinimumHeight(0);
    m_prefsCard->setMaximumHeight(QWIDGETSIZE_MAX);
    auto *prefsLayout = new QVBoxLayout(m_prefsCard);
    prefsLayout->setContentsMargins(18, 16, 18, 16);
    prefsLayout->setSpacing(14);

    m_prefsCardTitle = new ElaText(QString(), 15, m_prefsCard);
    m_prefsCardTitle->setStyleSheet(QStringLiteral("font-weight: bold;"));
    prefsLayout->addWidget(m_prefsCardTitle);

    auto *prefsForm = new QFormLayout();
    prefsForm->setSpacing(14);

    m_languageCaption = new ElaText(QString(), 13, m_prefsCard);
    m_languageCombo = new ElaComboBox(m_prefsCard);
    m_languageCombo->addItems({QStringLiteral("English"), QStringLiteral("中文")});
    m_languageCombo->setCurrentIndex(
        m_languageManager->language().startsWith(QLatin1String("zh")) ? 1 : 0);
    connect(m_languageCombo, &ElaComboBox::currentIndexChanged, this, [=](int index) {
        m_languageManager->setLanguage(index == 0 ? QStringLiteral("en") : QStringLiteral("zh_CN"));
    });

    m_concurrencyCaption = new ElaText(QString(), 13, m_prefsCard);
    m_concurrencyCombo = new ElaComboBox(m_prefsCard);
    m_concurrencyCombo->addItems({QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("4")});
    const int concurrencyIndex =
        m_concurrencyCombo->findText(QString::number(m_jobQueue->maxConcurrent()));
    m_concurrencyCombo->setCurrentIndex(concurrencyIndex >= 0 ? concurrencyIndex : 0);
    connect(m_concurrencyCombo, &ElaComboBox::currentIndexChanged, this, [this](int index) {
        if (index < 0) return;
        const int value = m_concurrencyCombo->itemText(index).toInt();
        m_jobQueue->setMaxConcurrent(value);
        QSettings settings(AppSettings::organization(), AppSettings::application());
        settings.setValue(QStringLiteral("jobs/maxConcurrent"), value);
    });

    m_notifyCaption = new ElaText(QString(), 13, m_prefsCard);
    m_notifyCheck = new ElaCheckBox(m_prefsCard);
    QSettings settings(AppSettings::organization(), AppSettings::application());
    m_notifyCheck->setChecked(settings.value(QStringLiteral("app/notifyOnFinish"), true).toBool());
    connect(m_notifyCheck, &ElaCheckBox::toggled, this, [](bool checked) {
        QSettings s(AppSettings::organization(), AppSettings::application());
        s.setValue(QStringLiteral("app/notifyOnFinish"), checked);
    });

    m_minimizeToTrayCaption = new ElaText(QString(), 13, m_prefsCard);
    m_minimizeToTrayCheck = new ElaCheckBox(m_prefsCard);
    m_minimizeToTrayCheck->setChecked(settings.value(QStringLiteral("app/minimizeToTray"), false).toBool());
    connect(m_minimizeToTrayCheck, &ElaCheckBox::toggled, this, [](bool checked) {
        QSettings s(AppSettings::organization(), AppSettings::application());
        s.setValue(QStringLiteral("app/minimizeToTray"), checked);
    });

    m_historyCaption = new ElaText(QString(), 13, m_prefsCard);
    m_clearHistoryButton = new ElaPushButton(m_prefsCard);
    m_clearHistoryButton->setFixedHeight(32);
    connect(m_clearHistoryButton, &ElaPushButton::clicked, m_recentFiles, &RecentFiles::clear);
    const auto syncHistoryButton = [this]() {
        m_clearHistoryButton->setEnabled(!m_recentFiles->files().isEmpty());
    };
    connect(m_recentFiles, &RecentFiles::changed, this, syncHistoryButton);
    syncHistoryButton();

    prefsForm->addRow(m_languageCaption, m_languageCombo);
    prefsForm->addRow(m_concurrencyCaption, m_concurrencyCombo);
    prefsForm->addRow(m_notifyCaption, m_notifyCheck);
    prefsForm->addRow(m_minimizeToTrayCaption, m_minimizeToTrayCheck);
    prefsForm->addRow(m_historyCaption, m_clearHistoryButton);
    prefsLayout->addLayout(prefsForm);

    containerLayout->addWidget(m_prefsCard);
    containerLayout->addStretch();

    scrollArea->setWidget(container);
    root->addWidget(scrollArea, 1);

    refresh();
    retranslateUi();
}

void SettingsPage::refresh()
{
    const bool valid = m_locator->isValid();
    m_statusValue->setText(valid ? trId("ffmpeg.found") : trId("ffmpeg.notFound"));
    m_ffmpegPathValue->setText(m_locator->ffmpegPath());
    m_ffprobePathValue->setText(m_locator->ffprobePath());
    m_versionValue->setText(m_locator->ffmpegVersion());
    m_capsValue->setText(trId("settings.caps")
                             .arg(m_caps->formatCount())
                             .arg(m_caps->encoderCount())
                             .arg(m_caps->decoderCount())
                             .arg(m_caps->filterCount())
                             .arg(m_caps->hwAccelCount()));

    const bool magickValid = m_magickLocator && m_magickLocator->isValid();
    m_magickStatusValue->setText(
        magickValid ? trId("magick.status.ready") : trId("magick.status.notFound"));
    m_magickPathValue->setText(magickValid ? m_magickLocator->magickPath() : QStringLiteral("-"));
    m_magickVersionValue->setText(
        magickValid && !m_magickLocator->magickVersion().isEmpty()
            ? m_magickLocator->magickVersion()
            : QStringLiteral("-"));
}

void SettingsPage::retranslateUi()
{
    m_titleLabel->setText(trId("settings.title"));
    m_engineCardTitle->setText(trId("settings.engineCard"));
    m_magickCardTitle->setText(trId("settings.magick.title"));
    m_magickStatusCaption->setText(trId("ffmpeg.status") + QStringLiteral(":"));
    m_magickPathCaption->setText(trId("settings.magick.path") + QStringLiteral(":"));
    m_magickVersionCaption->setText(trId("settings.magick.version") + QStringLiteral(":"));
    m_magickBrowseButton->setText(trId("settings.magick.browse"));
    m_magickResetButton->setText(trId("settings.magick.reset"));
    m_prefsCardTitle->setText(trId("settings.prefsCard"));

    m_statusCaption->setText(trId("ffmpeg.status") + QStringLiteral(":"));
    m_ffmpegPathCaption->setText(trId("ffmpeg.ffmpegPath") + QStringLiteral(":"));
    m_ffprobePathCaption->setText(trId("ffmpeg.ffprobePath") + QStringLiteral(":"));
    m_versionCaption->setText(trId("ffmpeg.version") + QStringLiteral(":"));
    m_capsCaption->setText(trId("media.title") + QStringLiteral(":"));
    m_languageCaption->setText(trId("settings.language") + QStringLiteral(":"));
    m_concurrencyCaption->setText(trId("settings.concurrency") + QStringLiteral(":"));
    m_notifyCaption->setText(trId("settings.notify") + QStringLiteral(":"));
    m_notifyCheck->setText(trId("settings.notify.desc"));
    m_minimizeToTrayCaption->setText(trId("settings.minimizeToTray") + QStringLiteral(":"));
    m_minimizeToTrayCheck->setText(trId("settings.minimizeToTray.desc"));
    m_historyCaption->setText(trId("common.recent") + QStringLiteral(":"));
    m_rescanButton->setText(trId("ffmpeg.rescan"));
    m_clearHistoryButton->setText(trId("settings.clearHistory"));
    refresh();
}
