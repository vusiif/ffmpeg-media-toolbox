#include "LanguageManager.h"
#include "app/AppSettings.h"
#include <QDebug>
#include <QFile>
#include <QSettings>

namespace {
bool shouldPersistLanguage()
{
    return !QCoreApplication::applicationName().startsWith(QLatin1String("tst_"));
}
} // namespace

LanguageManager::LanguageManager(QObject *parent)
    : QObject(parent)
{
    if (shouldPersistLanguage()) {
        QSettings settings(AppSettings::organization(), AppSettings::application());
        const QString saved = settings.value(QStringLiteral("app/language"),
                                             QStringLiteral("zh_CN")).toString().trimmed();
        if (!saved.isEmpty()) {
            m_language = saved;
        }
    }
    loadTranslation(m_language);
}

QString LanguageManager::language() const
{
    return m_language;
}

void LanguageManager::setLanguage(const QString &lang)
{
    if (m_language == lang) return;
    m_language = lang;
    if (shouldPersistLanguage()) {
        QSettings settings(AppSettings::organization(), AppSettings::application());
        settings.setValue(QStringLiteral("app/language"), lang);
    }
    loadTranslation(lang);
    emit languageChanged();
}

void LanguageManager::loadTranslation(const QString &lang)
{
    QCoreApplication::removeTranslator(&m_translator);

    const auto tryLoad = [this](const QString &code) -> bool {
        if (code.isEmpty()) return false;
        const QString name = QStringLiteral("ffmedia_%1.qm").arg(code);
        const QString resourcePath = QStringLiteral(":/i18n/") + name;
        const QString filePath = QCoreApplication::applicationDirPath() + QStringLiteral("/") + name;

        if (QFile::exists(resourcePath) && m_translator.load(resourcePath)) {
            QCoreApplication::installTranslator(&m_translator);
            qDebug() << "Loaded translation:" << resourcePath;
            return true;
        }
        if (QFile::exists(filePath) && m_translator.load(filePath)) {
            QCoreApplication::installTranslator(&m_translator);
            qDebug() << "Loaded translation:" << filePath;
            return true;
        }
        qWarning() << "Translation not found for" << code << "- tried" << resourcePath << filePath;
        return false;
    };

    if (lang.isEmpty()) {
        return;
    }

    if (!tryLoad(lang) && lang != QLatin1String("en")) {
        qWarning() << "Falling back to English translation for" << lang;
        tryLoad(QStringLiteral("en"));
    }
}
