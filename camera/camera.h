#ifndef CAMERA_H
#define CAMERA_H

#include <QObject>
#include <QProcess>
#include <QImage>
#include <QByteArray>
#include <QTimer>

class Camera : public QObject
{
    Q_OBJECT

public:
    explicit Camera(QObject *parent = nullptr);
    ~Camera() override;

    void start(int cameraIndex = 0);
    void stop();
    void requestFrame() { m_frameRequested = true; }

signals:
    void frameReady(const QImage &image);
    void errorOccurred(const QString &message);

private:
    void readOutput();
    void fail(const QString &message);

    QProcess m_process;

    QByteArray m_buffer;
    QByteArray m_errorTail;

    QTimer m_frameTimeout;

    bool m_frameRequested = false;
    bool m_stopping = false;
    bool m_failed = false;
};

#endif // CAMERA_H
