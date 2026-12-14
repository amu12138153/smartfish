#ifndef FISHDETECTOR_H
#define FISHDETECTOR_H

#include <QDateTime>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QImage>
#include <QObject>
#include <QString>

#include <memory>

#include "../data/waterdata.h"

class FishDetector : public QObject
{
    Q_OBJECT

public:
    explicit FishDetector(QObject *parent = nullptr);
    ~FishDetector() override;

    // 摄像头只更新缓存，每轮水质采集触发一次推理。
    void updateFrame(const QImage &image);
    void detect(const WaterData &data);
    void cameraFailed(const QString &message);

signals:
    void resultReady(const QImage &image,
                     const WaterData &data,
                     const QString &report);

    void statusChanged(const QString &message);

private:
    struct Engine;

    struct Result
    {
        QImage image;
        WaterData water;
        QDateTime frameTime;
        int normalCount = 0;
        int hypoxiaCount = 0;
        qint64 elapsedMs = 0;
        QString error;
    };

    Result runInference(const QImage &image,
                        const WaterData &data,
                        const QDateTime &frameTime);

    void onFinished();
    void reportError(const QString &message);

    std::unique_ptr<Engine> m_engine;
    QFutureWatcher<Result> m_watcher;

    QImage m_latestFrame;
    QDateTime m_frameTime;
    QElapsedTimer m_frameAge;
    QString m_warning;
    bool m_busy = false;
    bool m_hasResult = false;
    bool m_cameraFailed = false;
};

#endif // FISHDETECTOR_H
