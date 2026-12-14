#include "mainwindow.h"
#include "../inference/fishdetector.h"

#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPixmap>
#include <QResizeEvent>
#include <QSizePolicy>

MainWindow::MainWindow(
    const QString &port,
    QWidget *parent
)
    : QWidget(parent),
      m_collector(port)
{
    setWindowTitle("鱼缸水质与摄像头监测");
    resize(1100, 650);

    // 左侧视频区域
    m_video = new QLabel("等待首次推理...", this);

    m_video->setAlignment(Qt::AlignCenter);
    m_video->setMinimumSize(320, 240);

    m_video->setSizePolicy(
        QSizePolicy::Ignored,
        QSizePolicy::Expanding
    );

    // 右侧水质参数
    m_temperature = new QLabel("水温：-- ℃", this);
    m_oxygen = new QLabel("溶解氧：-- mg/L", this);
    m_ph = new QLabel("pH：--", this);
    m_time = new QLabel("等待接收数据", this);

    m_time->setWordWrap(true);

    // 底部统一状态
    m_status = new QLabel(this);
    m_status->setWordWrap(true);

    // 右侧参数布局
    QVBoxLayout *dataLayout = new QVBoxLayout;

    dataLayout->setSpacing(20);
    dataLayout->addWidget(m_temperature);
    dataLayout->addWidget(m_oxygen);
    dataLayout->addWidget(m_ph);
    dataLayout->addStretch();
    dataLayout->addWidget(m_time);

    // 左侧视频、右侧参数
    QHBoxLayout *contentLayout = new QHBoxLayout;

    contentLayout->setSpacing(20);
    contentLayout->addWidget(m_video, 2);
    contentLayout->addLayout(dataLayout, 1);

    QVBoxLayout *rootLayout = new QVBoxLayout(this);

    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(12);

    rootLayout->addLayout(contentLayout, 1);
    rootLayout->addWidget(m_status);

    setStyleSheet(
        "QWidget { background: #10243a; }"
        "QLabel { color: white; font-size: 22px; }"
    );

    m_video->setStyleSheet(
        "background: black;"
        "color: #afc4d8;"
    );

    m_time->setStyleSheet(
        "color: #afc4d8;"
        "font-size: 15px;"
    );

    m_status->setStyleSheet(
        "color: #ffd166;"
        "font-size: 16px;"
    );

    m_waterState = "等待数据";
    m_cameraState = "等待画面";

    FishDetector *detector = new FishDetector(this);

    // 摄像头只更新推理缓存，保留屏幕上最近一次完成的结果。
    connect(&m_camera, &Camera::frameReady,
            detector, &FishDetector::updateFrame);

    connect(&m_camera, &Camera::errorOccurred,
            detector, &FishDetector::cameraFailed);

    // 复用水质采集的 5 秒周期。
    connect(&m_collector, &WaterCollector::dataReady,
            detector, &FishDetector::detect);

    connect(
        detector,
        &FishDetector::resultReady,
        this,
        [this](const QImage &image,
               const WaterData &data,
               const QString &report)
        {
            // 在同一次界面更新中显示原帧、检测框和对应的水质。
            updateData(data);
            updateFrame(image);
            m_time->setText(m_time->text() + "\n\n" + report);
        }
    );

    connect(detector, &FishDetector::statusChanged,
            m_status, &QLabel::setText);

    // 启动水质采集
    if (!m_collector.start())
    {
        m_waterState = "串口打开失败";
    }

    updateStatus();

    // 启动编号0的IMX219摄像头
    m_camera.start(0);
}

void MainWindow::updateData(const WaterData &data)
{
    const bool temperatureOk =
        data.doData.temperatureValid();

    const bool oxygenOk =
        data.doData.oxygenValid();

    const bool phOk =
        data.phData.isValid();

    m_temperature->setText(
        QString("水温：%1 ℃").arg(
            temperatureOk
                ? QString::number(
                      data.doData.temperatureC, 'f', 1)
                : "--"
        )
    );

    m_oxygen->setText(
        QString("溶解氧：%1 mg/L").arg(
            oxygenOk
                ? QString::number(
                      data.doData.oxygenMgL, 'f', 2)
                : "--"
        )
    );

    m_ph->setText(
        QString("pH：%1").arg(
            phOk
                ? QString::number(
                      data.phData.ph, 'f', 2)
                : "--"
        )
    );

    m_time->setText(
        QString(
            "DO/水温接收时间：%1\n"
            "pH接收时间：%2"
        )
        .arg(
            data.doReadAt.isValid()
                ? data.doReadAt.toString("HH:mm:ss")
                : "--"
        )
        .arg(
            data.phReadAt.isValid()
                ? data.phReadAt.toString("HH:mm:ss")
                : "--"
        )
    );

    m_waterState =
        temperatureOk && oxygenOk && phOk
            ? "采集成功"
            : "存在无效数据";

    updateStatus();
}

void MainWindow::updateFrame(const QImage &image)
{
    m_lastFrame = image;

    renderVideo();

    if (m_cameraState != "显示中")
    {
        m_cameraState = "显示中";
        updateStatus();
    }
}

void MainWindow::renderVideo()
{
    if (m_lastFrame.isNull())
    {
        return;
    }

    m_video->setPixmap(
        QPixmap::fromImage(m_lastFrame).scaled(
            m_video->contentsRect().size(),
            Qt::KeepAspectRatio,
            Qt::SmoothTransformation
        )
    );
}

void MainWindow::updateStatus()
{
    m_status->setText(
        QString("水质：%1    摄像头：%2")
            .arg(m_waterState)
            .arg(m_cameraState)
    );
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);

    renderVideo();
}
