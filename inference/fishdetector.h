#ifndef FISHDETECTOR_H
#define FISHDETECTOR_H

#include <QFutureWatcher>
#include <QObject>
#include <memory>

#include "../data/detectionresult.h"
#include "../data/waterdata.h"

class FishDetector : public QObject
{
    Q_OBJECT

public:
    explicit FishDetector(QObject *parent = nullptr);
    ~FishDetector() override;

    bool detect(const QImage &image, const WaterData &data, const QDateTime &frameTime);

signals:
    void resultReady(const DetectionResult &result);

private:
    struct Engine;
    DetectionResult runInference(const QImage &image,
                                 const WaterData &data,
                                 const QDateTime &frameTime);

    std::unique_ptr<Engine> m_engine;
    QFutureWatcher<DetectionResult> m_watcher;
    bool m_busy = false;
};

#endif // FISHDETECTOR_H
