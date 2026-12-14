#include "camera.h"

#include <QImageReader>
#include <QStringList>

Camera::Camera(QObject *parent)
    : QObject(parent)
{
    // 视频数据和日志必须使用独立通道
    m_process.setProcessChannelMode(
        QProcess::SeparateChannels
    );

    m_frameTimeout.setSingleShot(true);

    connect(
        &m_process,
        &QProcess::readyReadStandardOutput,
        this,
        &Camera::readOutput
    );

    connect(
        &m_process,
        &QProcess::readyReadStandardError,
        this,
        [this]()
        {
            // 保留最近的日志，用于报告错误
            m_errorTail = (
                m_errorTail +
                m_process.readAllStandardError()
            ).right(4096);
        }
    );

    connect(
        &m_process,
        &QProcess::started,
        this,
        [this]()
        {
            // 等待第一帧，最多10秒
            m_frameTimeout.start(10000);
        }
    );

    connect(
        &m_process,
        &QProcess::errorOccurred,
        this,
        [this](QProcess::ProcessError)
        {
            fail(
                "摄像头进程错误：" +
                m_process.errorString()
            );
        }
    );

    connect(
        &m_process,
        QOverload<int, QProcess::ExitStatus>::of(
            &QProcess::finished
        ),
        this,
        [this](int exitCode, QProcess::ExitStatus)
        {
            if (!m_stopping && !m_failed)
            {
                fail(
                    QString("摄像头进程退出，退出码 %1")
                        .arg(exitCode)
                );
            }
        }
    );

    connect(
        &m_frameTimeout,
        &QTimer::timeout,
        this,
        [this]()
        {
            fail("摄像头未返回可解码的画面");
        }
    );
}

Camera::~Camera()
{
    // 防止成员析构期间再次调用本类的回调
    disconnect(&m_process, nullptr, this, nullptr);
    disconnect(&m_frameTimeout, nullptr, this, nullptr);

    stop();
}

void Camera::start(int cameraIndex)
{
    if (m_process.state() != QProcess::NotRunning)
    {
        return;
    }

    m_stopping = false;
    m_failed = false;

    m_buffer.clear();
    m_errorTail.clear();

    const auto formats =
        QImageReader::supportedImageFormats();

    if (!formats.contains("jpeg") &&
        !formats.contains("jpg"))
    {
        fail("当前Qt环境缺少JPEG解码支持");
        return;
    }

    QStringList arguments;

    arguments
        << "--camera" << QString::number(cameraIndex)
        << "--timeout" << "0"
        << "--nopreview"
        << "--width" << "640"
        << "--height" << "480"
        << "--framerate" << "15"
        << "--codec" << "mjpeg"
        << "--quality" << "70"
        << "--flush"
        << "--output" << "-";

    // 输出到管道，由本程序读取，不写视频文件
    m_process.start(
        "rpicam-vid",
        arguments,
        QIODevice::ReadOnly
    );
}

void Camera::stop()
{
    m_frameRequested = false;
    m_stopping = true;

    m_frameTimeout.stop();

    if (m_process.state() != QProcess::NotRunning)
    {
        m_process.terminate();

        if (!m_process.waitForFinished(1000))
        {
            m_process.kill();
            m_process.waitForFinished(1000);
        }
    }

    m_buffer.clear();

    m_stopping = false;
}

void Camera::readOutput()
{
    const QByteArray bytes =
        m_process.readAllStandardOutput();

    if (m_stopping || m_failed)
    {
        return;
    }

    m_buffer.append(bytes);

    // 防止异常数据持续积累
    if (m_buffer.size() > 4 * 1024 * 1024)
    {
        fail("摄像头视频缓冲区异常");
        return;
    }

    const QByteArray jpegStart("\xFF\xD8", 2);
    const QByteArray jpegEnd("\xFF\xD9", 2);

    QByteArray latestJpeg;

    // 从连续MJPEG数据中取出完整JPEG帧
    while (true)
    {
        const int start = m_buffer.indexOf(jpegStart);

        if (start < 0)
        {
            // 保留可能跨越两次读取的JPEG起始字节
            if (m_buffer.endsWith(char(0xFF)))
            {
                m_buffer = QByteArray(1, char(0xFF));
            }
            else
            {
                m_buffer.clear();
            }

            break;
        }

        if (start > 0)
        {
            m_buffer.remove(0, start);
        }

        const int end = m_buffer.indexOf(jpegEnd, 2);

        if (end < 0)
        {
            // 当前帧尚未接收完整
            break;
        }

        // 如果一次收到多帧，显示其中最新的一帧
        latestJpeg = m_buffer.left(end + 2);

        m_buffer.remove(0, end + 2);
    }

    if (latestJpeg.isEmpty())
    {
        return;
    }

    // 保持 CSI 流就绪，只在分钟采样或确认时解码下一张完整图像。
    m_frameTimeout.start(5000);
    if (!m_frameRequested)
        return;

    QImage image;

    if (image.loadFromData(latestJpeg, "JPEG"))
    {
        m_frameRequested = false;

        emit frameReady(image);
    }
}

void Camera::fail(const QString &message)
{
    if (m_stopping || m_failed)
    {
        return;
    }

    m_failed = true;

    stop();

    QString detail = message;

    const QString log =
        QString::fromLocal8Bit(m_errorTail).trimmed();

    if (!log.isEmpty())
    {
        detail += "\n" + log;
    }

    emit errorOccurred(detail);
}
