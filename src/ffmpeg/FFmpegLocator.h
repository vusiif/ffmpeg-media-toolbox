#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QSettings>

class FFmpegLocator : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString ffmpegPath READ ffmpegPath NOTIFY pathsChanged)
    Q_PROPERTY(QString ffprobePath READ ffprobePath NOTIFY pathsChanged)
    Q_PROPERTY(QString ffmpegVersion READ ffmpegVersion NOTIFY pathsChanged)
    Q_PROPERTY(bool isValid READ isValid NOTIFY pathsChanged)

public:
    explicit FFmpegLocator(QObject *parent = nullptr);
    ~FFmpegLocator() override;

    QString ffmpegPath() const;
    QString ffprobePath() const;
    QString ffmpegVersion() const;
    bool isValid() const;

    Q_INVOKABLE bool autoDetect();
    Q_INVOKABLE void autoDetectAsync();
    Q_INVOKABLE bool waitForDetection(int timeoutMs = 10000);
    Q_INVOKABLE bool setCustomPaths(const QString &ffmpeg, const QString &ffprobe);
    Q_INVOKABLE void resetToAutoDetect();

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
        ProbeResult ffmpeg;
        ProbeResult ffprobe;
    };

    static ProbeResult probe(const QString &candidate);
    static QString findInPath(const QString &executable);
    static QString findCommonLocations(const QString &executable, const QString &appDir = {});
    void loadSavedPaths();
    void savePaths() const;

    QString m_ffmpegPath;
    QString m_ffprobePath;
    QString m_ffmpegVersion;
    bool m_customPaths = false;
    bool m_detectionDone = false;
    quint64 m_detectGeneration = 0;
    QFutureWatcher<DetectResult> *m_watcher = nullptr;
};
