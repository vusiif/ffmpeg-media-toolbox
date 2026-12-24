#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <memory>

class MagickLocator : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString magickPath READ magickPath NOTIFY pathsChanged)
    Q_PROPERTY(QString magickVersion READ magickVersion NOTIFY pathsChanged)
    Q_PROPERTY(bool isValid READ isValid NOTIFY pathsChanged)

public:
    explicit MagickLocator(QObject *parent = nullptr);
    explicit MagickLocator(const QString &settingsFilePath, QObject *parent = nullptr);
    ~MagickLocator() override;

    QString magickPath() const;
    QString magickVersion() const;
    bool isValid() const;

    bool autoDetect();
    void autoDetectAsync();
    bool waitForDetection(int timeoutMs = 5000);
    void setCustomPath(const QString &path);
    void resetToAutoDetect();

signals:
    void pathsChanged();
    void detectionFinished(bool found);

private:
    struct ProbeResult {
        QString path;
        QString version;
    };

    struct DetectResult {
        quint64 generation = 0;
        ProbeResult magick;
    };

    static ProbeResult probe(const QString &candidate);
    static QStringList candidatePaths(const QString &appDir = {});
    static DetectResult detect(quint64 generation, const QString &appDir);
    std::unique_ptr<QSettings> makeSettings() const;
    void loadSavedPaths();
    void savePaths() const;

    QString m_settingsFilePath;
    QString m_magickPath;
    QString m_magickVersion;
    bool m_customPath = false;
    bool m_detectionDone = false;
    quint64 m_detectGeneration = 0;
    QFutureWatcher<DetectResult> *m_watcher = nullptr;
};
