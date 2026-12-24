#include "PresetManager.h"

#include "app/AppSettings.h"
#include "i18n/TrId.h"

#include <QSettings>

namespace {
QString localizedOrFallback(const QString &key, const QString &fallback)
{
    const QString text = trId(key.toUtf8().constData());
    return (text == key || text.isEmpty()) ? fallback : text;
}

bool isValidUserName(const QString &trimmedName)
{
    return !trimmedName.isEmpty() &&
           !trimmedName.contains(QLatin1Char('/')) &&
           !trimmedName.contains(QLatin1Char('\\'));
}
} // namespace

PresetManager::PresetManager(QObject *parent, const QString &settingsFilePath)
    : QObject(parent)
    , m_settingsFilePath(settingsFilePath)
{
}

std::unique_ptr<QSettings> PresetManager::makeSettings() const
{
    if (!m_settingsFilePath.isEmpty()) {
        return std::make_unique<QSettings>(m_settingsFilePath, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(AppSettings::organization(), AppSettings::application());
}

QList<PresetManager::PresetInfo> PresetManager::defaultBuiltInPresets()
{
    QList<PresetInfo> list;

    // 1. WeChat Share (<=25MB)
    {
        PresetInfo p;
        p.id = QStringLiteral("preset.scenario.wechat");
        p.name = localizedOrFallback(p.id, QStringLiteral("WeChat Share (<=25MB)"));
        p.isBuiltIn = true;
        p.values.insert(QStringLiteral("format"), QStringLiteral("mp4"));
        p.values.insert(QStringLiteral("videoCodec"), QStringLiteral("H.264"));
        p.values.insert(QStringLiteral("audioCodec"), QStringLiteral("AAC"));
        p.values.insert(QStringLiteral("rateControl"), 1); // target size
        p.values.insert(QStringLiteral("targetSizeMB"), 25.0);
        p.values.insert(QStringLiteral("twoPass"), true);
        p.values.insert(QStringLiteral("speedPreset"), QStringLiteral("medium"));
        p.values.insert(QStringLiteral("pixFmt"), QStringLiteral("yuv420p"));
        p.values.insert(QStringLiteral("preserveAllStreams"), true);
        p.values.insert(QStringLiteral("audioBitrate"), QStringLiteral("128k"));
        list.append(p);
    }

    // 2. Discord Clip (<=10MB)
    {
        PresetInfo p;
        p.id = QStringLiteral("preset.scenario.discord");
        p.name = localizedOrFallback(p.id, QStringLiteral("Discord Clip (<=10MB)"));
        p.isBuiltIn = true;
        p.values.insert(QStringLiteral("format"), QStringLiteral("mp4"));
        p.values.insert(QStringLiteral("videoCodec"), QStringLiteral("H.264"));
        p.values.insert(QStringLiteral("audioCodec"), QStringLiteral("AAC"));
        p.values.insert(QStringLiteral("rateControl"), 1); // target size
        p.values.insert(QStringLiteral("targetSizeMB"), 10.0);
        p.values.insert(QStringLiteral("twoPass"), true);
        p.values.insert(QStringLiteral("speedPreset"), QStringLiteral("fast"));
        p.values.insert(QStringLiteral("pixFmt"), QStringLiteral("yuv420p"));
        p.values.insert(QStringLiteral("preserveAllStreams"), true);
        p.values.insert(QStringLiteral("audioBitrate"), QStringLiteral("96k"));
        list.append(p);
    }

    // 3. Bilibili HQ (HEVC)
    {
        PresetInfo p;
        p.id = QStringLiteral("preset.scenario.bilibili");
        p.name = localizedOrFallback(p.id, QStringLiteral("Bilibili HQ (HEVC)"));
        p.isBuiltIn = true;
        p.values.insert(QStringLiteral("format"), QStringLiteral("mp4"));
        p.values.insert(QStringLiteral("videoCodec"), QStringLiteral("H.265 / HEVC"));
        p.values.insert(QStringLiteral("audioCodec"), QStringLiteral("AAC"));
        p.values.insert(QStringLiteral("rateControl"), 0); // CRF
        p.values.insert(QStringLiteral("crf"), 18);
        p.values.insert(QStringLiteral("speedPreset"), QStringLiteral("slow"));
        p.values.insert(QStringLiteral("pixFmt"), QStringLiteral("yuv420p"));
        p.values.insert(QStringLiteral("preserveAllStreams"), true);
        p.values.insert(QStringLiteral("audioBitrate"), QStringLiteral("320k"));
        list.append(p);
    }

    // 4. Mobile Space Saver (HEVC)
    {
        PresetInfo p;
        p.id = QStringLiteral("preset.scenario.mobile");
        p.name = localizedOrFallback(p.id, QStringLiteral("Mobile Space Saver (HEVC)"));
        p.isBuiltIn = true;
        p.values.insert(QStringLiteral("format"), QStringLiteral("mp4"));
        p.values.insert(QStringLiteral("videoCodec"), QStringLiteral("H.265 / HEVC"));
        p.values.insert(QStringLiteral("audioCodec"), QStringLiteral("AAC"));
        p.values.insert(QStringLiteral("rateControl"), 0); // CRF
        p.values.insert(QStringLiteral("crf"), 26);
        p.values.insert(QStringLiteral("speedPreset"), QStringLiteral("medium"));
        p.values.insert(QStringLiteral("pixFmt"), QStringLiteral("yuv420p"));
        p.values.insert(QStringLiteral("preserveAllStreams"), true);
        p.values.insert(QStringLiteral("audioBitrate"), QStringLiteral("128k"));
        list.append(p);
    }

    // 5. Web Optimized (H.264)
    {
        PresetInfo p;
        p.id = QStringLiteral("preset.scenario.web");
        p.name = localizedOrFallback(p.id, QStringLiteral("Web Optimized (H.264)"));
        p.isBuiltIn = true;
        p.values.insert(QStringLiteral("format"), QStringLiteral("mp4"));
        p.values.insert(QStringLiteral("videoCodec"), QStringLiteral("H.264"));
        p.values.insert(QStringLiteral("audioCodec"), QStringLiteral("AAC"));
        p.values.insert(QStringLiteral("rateControl"), 0); // CRF
        p.values.insert(QStringLiteral("crf"), 22);
        p.values.insert(QStringLiteral("speedPreset"), QStringLiteral("medium"));
        p.values.insert(QStringLiteral("pixFmt"), QStringLiteral("yuv420p"));
        p.values.insert(QStringLiteral("preserveAllStreams"), true);
        p.values.insert(QStringLiteral("audioBitrate"), QStringLiteral("192k"));
        list.append(p);
    }

    // 6. Audio Extract (MP3 320k)
    {
        PresetInfo p;
        p.id = QStringLiteral("preset.scenario.audioMp3");
        p.name = localizedOrFallback(p.id, QStringLiteral("Audio Extract (MP3 320k)"));
        p.isBuiltIn = true;
        p.values.insert(QStringLiteral("format"), QStringLiteral("mp3"));
        p.values.insert(QStringLiteral("audioCodec"), QStringLiteral("MP3"));
        p.values.insert(QStringLiteral("audioBitrate"), QStringLiteral("320k"));
        list.append(p);
    }

    // 7. Audio Lossless (FLAC)
    {
        PresetInfo p;
        p.id = QStringLiteral("preset.scenario.audioFlac");
        p.name = localizedOrFallback(p.id, QStringLiteral("Audio Lossless (FLAC)"));
        p.isBuiltIn = true;
        p.values.insert(QStringLiteral("format"), QStringLiteral("flac"));
        p.values.insert(QStringLiteral("audioCodec"), QStringLiteral("FLAC"));
        list.append(p);
    }

    return list;
}

QList<PresetManager::PresetInfo> PresetManager::allPresets() const
{
    QList<PresetInfo> list = defaultBuiltInPresets();

    auto s = makeSettings();
    s->beginGroup(QStringLiteral("presets"));
    const QStringList userGroups = s->childGroups();
    for (const QString &ug : userGroups) {
        s->beginGroup(ug);
        PresetInfo p;
        p.id = ug;
        p.name = ug;
        p.isBuiltIn = false;
        const QStringList keys = s->childKeys();
        for (const QString &k : keys) {
            p.values.insert(k, s->value(k));
        }
        s->endGroup();
        list.append(p);
    }
    s->endGroup();

    return list;
}

bool PresetManager::isBuiltIn(const QString &name) const
{
    if (name.trimmed().isEmpty()) return false;
    const auto defaults = defaultBuiltInPresets();
    for (const auto &p : defaults) {
        if (p.name == name || p.id == name) {
            return true;
        }
    }
    return false;
}

QStringList PresetManager::names() const
{
    QStringList list;
    const auto defaults = defaultBuiltInPresets();
    for (const auto &p : defaults) {
        list.append(p.name);
    }

    auto s = makeSettings();
    s->beginGroup(QStringLiteral("presets"));
    const QStringList userGroups = s->childGroups();
    s->endGroup();

    for (const QString &ug : userGroups) {
        if (!list.contains(ug)) {
            list.append(ug);
        }
    }
    return list;
}

void PresetManager::save(const QString &name, const QVariantMap &values)
{
    const QString trimmed = name.trimmed();
    if (!isValidUserName(trimmed) || isBuiltIn(trimmed)) return;

    auto s = makeSettings();
    s->beginGroup(QStringLiteral("presets"));
    s->beginGroup(trimmed);
    s->remove(QString());
    for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
        s->setValue(it.key(), it.value());
    }
    s->endGroup();
    s->endGroup();
    s->sync();
    emit presetsChanged();
}

QVariantMap PresetManager::load(const QString &name) const
{
    if (name.trimmed().isEmpty()) return {};

    const auto defaults = defaultBuiltInPresets();
    for (const auto &p : defaults) {
        if (p.name == name || p.id == name) {
            return p.values;
        }
    }

    QVariantMap map;
    auto s = makeSettings();
    s->beginGroup(QStringLiteral("presets"));
    s->beginGroup(name);
    const QStringList keys = s->childKeys();
    for (const QString &key : keys) {
        map.insert(key, s->value(key));
    }
    s->endGroup();
    s->endGroup();
    return map;
}

void PresetManager::remove(const QString &name)
{
    if (isBuiltIn(name)) {
        return; // Built-in presets are protected from deletion
    }

    auto s = makeSettings();
    s->beginGroup(QStringLiteral("presets"));
    s->remove(name);
    s->endGroup();
    s->sync();
    emit presetsChanged();
}
