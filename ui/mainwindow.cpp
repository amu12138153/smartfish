#include "mainwindow.h"
#include "../config/systemconfig.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QVBoxLayout>
#include <QVariant>

namespace
{
QString timeText(const QDateTime &date)
{
    return date.isValid() ? date.toString("HH:mm:ss") : QStringLiteral("--:--:--");
}

QLabel *addLabel(QVBoxLayout *layout, const QString &text, const char *role)
{
    QLabel *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setProperty("role", QString::fromLatin1(role));
    label->setWordWrap(true);
    layout->addWidget(label);
    return label;
}
}

MainWindow::MainWindow(const QString &port, QWidget *parent)
    : QWidget(parent), m_controller(port)
{
    setWindowTitle("鱼缸缺氧监测与增氧控制");
    resize(1100, 650);

    setStyleSheet(
        "QWidget { background: #10243a; }"
        "QLabel { color: #f3f8ff; font-size: 18px; }"
        "QLabel[role='section'] { color: #66dbcd; font-size: 16px; font-weight: bold; }"
        "QLabel[role='meta'] { color: #afc4d8; font-size: 14px; }"
        "QLabel[role='value'] { font-size: 22px; font-weight: bold; }"
        "QLabel[role='status'] { color: #ffd166; font-size: 16px; }"
    );

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(12);
    QHBoxLayout *content = new QHBoxLayout;
    content->setSpacing(20);
    root->addLayout(content, 1);

    QVBoxLayout *left = new QVBoxLayout;
    content->addLayout(left, 2);
    m_video = new QLabel("等待第一帧图像", this);
    m_video->setAlignment(Qt::AlignCenter);
    m_video->setMinimumSize(320, 240);
    m_video->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_video->setStyleSheet("background: #050e18; color: #afc4d8;");
    left->addWidget(m_video, 1);
    m_frameTime = addLabel(left, "每分钟更新图像和水质", "meta");

    QVBoxLayout *right = new QVBoxLayout;
    right->setSpacing(8);
    content->addLayout(right, 1);
    addLabel(right, "实时水质", "section");
    m_water = addLabel(right, "水温  -- ℃\n溶解氧  -- mg/L\npH  --", "text");
    m_waterTime = addLabel(right, "等待本轮采集", "meta");

    right->addStretch();
    addLabel(right, "最近一次模型推理", "section");
    m_ratio = addLabel(right, "缺氧比例  --", "value");
    m_counts = addLabel(right, QString("养殖总数  %1 条").arg(SystemConfig::FishCount), "text");
    m_detectionTime = addLabel(right, "等待有效检测", "meta");

    right->addStretch();
    addLabel(right, "水泵控制", "section");
    m_output = addLabel(right, "正在申请 GPIO12", "value");
    m_timing = addLabel(right, "--:--", "meta");
    addLabel(right, "显示控制输出，未接入水泵运行反馈", "meta");
    m_status = addLabel(root, "正在初始化采集设备", "status");

    connect(&m_controller, &PumpController::waterReady, this, &MainWindow::updateData);
    connect(&m_controller, &PumpController::imageReady, this, &MainWindow::updateFrame);
    connect(&m_controller, &PumpController::detectionReady, this, &MainWindow::updateDetection);
    connect(&m_controller, &PumpController::statusChanged, m_status, &QLabel::setText);
    connect(&m_controller, &PumpController::pumpChanged, this,
            [this](const QString &output, const QString &timing)
    {
        m_output->setText(output);
        m_timing->setText(timing);
    });

    m_controller.start();
}

void MainWindow::updateData(const WaterData &water)
{
    const auto &probe = water.doData;
    const QString temperature = probe.temperatureValid()
        ? QString::number(probe.temperatureC, 'f', 1) : QStringLiteral("--");
    const QString oxygen = probe.oxygenValid()
        ? QString::number(probe.oxygenMgL, 'f', 2) : QStringLiteral("--");
    const QString ph = water.phData.isValid()
        ? QString::number(water.phData.ph, 'f', 2) : QStringLiteral("--");

    m_water->setText(QString("水温  %1 ℃\n溶解氧  %2 mg/L\npH  %3")
                     .arg(temperature).arg(oxygen).arg(ph));
    m_waterTime->setText(QString("DO / 水温 %1    pH %2")
                         .arg(timeText(water.doReadAt)).arg(timeText(water.phReadAt)));
}

void MainWindow::updateDetection(const DetectionResult &result)
{
    const int count = SystemConfig::FishCount;
    const bool valid = result.total() > 0 && result.total() <= count;
    m_counts->setText(QString("养殖  %1 条    检出  %2 条\n正常  %3 条    缺氧  %4 条")
                      .arg(count).arg(result.total())
                      .arg(result.normalCount).arg(result.hypoxiaCount));
    m_ratio->setText(valid
        ? QString("缺氧比例  %1%").arg(100.0 * result.hypoxiaCount / count, 0, 'f', 1)
        : QStringLiteral("缺氧比例  待确认"));
    m_detectionTime->setText(QString("推理帧 %1    耗时 %2 ms")
                              .arg(timeText(result.frameTime)).arg(result.elapsedMs));
}

void MainWindow::updateFrame(const QImage &image, const QDateTime &time, bool annotated)
{
    m_lastFrame = image;
    m_frameTime->setText((annotated ? "检测画面  " : "采集原图  ")
                         + timeText(time));
    renderVideo();
}

void MainWindow::renderVideo()
{
    if (!m_lastFrame.isNull())
    {
        m_video->setPixmap(QPixmap::fromImage(m_lastFrame).scaled(
            m_video->contentsRect().size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    renderVideo();
}
