#ifndef PUMPCONTROLLER_H
#define PUMPCONTROLLER_H

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include "../acquisition/watercollector.h"
#include "../camera/camera.h"
#include "../hardware/pumpdriver.h"
#include "../inference/fishdetector.h"

class PumpController : public QObject
{
    Q_OBJECT

public:
    explicit PumpController(const QString &port, QObject *parent = nullptr);
    void start();

signals:
    void waterReady(const WaterData &water);
    void imageReady(const QImage &image, const QDateTime &time, bool annotated);
    void detectionReady(const DetectionResult &result);
    void statusChanged(const QString &message);
    void pumpChanged(const QString &output, const QString &timing);

private:
    enum class Phase { Idle, Water, Frame, Inference, Gap };

    void sample();
    void startMinute();
    void onWater(const WaterData &water);
    void requestFrame();
    void onFrame(const QImage &image);
    void onResult(const DetectionResult &result);
    void decide();
    void cancelRound(const QString &reason);
    void setStatus(const QString &message);
    void updateClock();
    bool validWater() const;
    bool outputOn() const;

    PumpDriver m_driver;
    WaterCollector m_collector;
    Camera m_camera;
    FishDetector m_detector;
    QTimer m_minute;
    QTimer m_gap;
    QTimer m_timeout;
    QTimer m_refresh;
    QElapsedTimer m_clock;

    Phase m_phase = Phase::Idle;
    WaterData m_water;
    QImage m_pendingImage;
    QDateTime m_pendingTime;
    bool m_cameraFailed = false;
    bool m_due = false;
    int m_frames = 0;
    int m_votes = 0;
    int m_incomplete = 0;
    qint64 m_nextSample = 0;
    qint64 m_nextReview = 0;
    qint64 m_roundStart = 0;
    qint64 m_frameStart = 0;
    qint64 m_lastSwitch = 0;
};

#endif // PUMPCONTROLLER_H
