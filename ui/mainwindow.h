#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QWidget>
#include "../control/pumpcontroller.h"

class QLabel;
class QResizeEvent;

class MainWindow : public QWidget
{
public:
    explicit MainWindow(const QString &port, QWidget *parent = nullptr);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateData(const WaterData &water);
    void updateDetection(const DetectionResult &result);
    void updateFrame(const QImage &image, const QDateTime &time, bool annotated);
    void renderVideo();

    PumpController m_controller;
    QImage m_lastFrame;
    QLabel *m_video;
    QLabel *m_frameTime;
    QLabel *m_water;
    QLabel *m_waterTime;
    QLabel *m_counts;
    QLabel *m_ratio;
    QLabel *m_detectionTime;
    QLabel *m_output;
    QLabel *m_timing;
    QLabel *m_status;
};

#endif // MAINWINDOW_H
