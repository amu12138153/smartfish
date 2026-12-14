#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QWidget>
#include <QImage>

#include "../acquisition/watercollector.h"
#include "../camera/camera.h"

class QLabel;
class QResizeEvent;

class MainWindow : public QWidget
{
public:
    explicit MainWindow(
        const QString &port,
        QWidget *parent = nullptr
    );

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateData(const WaterData &data);
    void updateFrame(const QImage &image);

    void renderVideo();
    void updateStatus();

    WaterCollector m_collector;
    Camera m_camera;

    QLabel *m_video;
    QLabel *m_temperature;
    QLabel *m_oxygen;
    QLabel *m_ph;
    QLabel *m_time;
    QLabel *m_status;

    QImage m_lastFrame;

    QString m_waterState;
    QString m_cameraState;
};

#endif // MAINWINDOW_H