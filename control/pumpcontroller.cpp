#include "pumpcontroller.h"
#include "../config/systemconfig.h"

#include <QDebug>

using namespace SystemConfig;

namespace
{
QString duration(qint64 seconds)
{
    return QString("%1:%2").arg(seconds / 60, 2, 10, QChar('0'))
                           .arg(seconds % 60, 2, 10, QChar('0'));
}
}

PumpController::PumpController(const QString &port, QObject *parent)
    : QObject(parent), m_collector(port)
{
    m_minute.setSingleShot(true);
    m_minute.setTimerType(Qt::PreciseTimer);
    m_minute.setInterval(SampleMs);
    m_refresh.setInterval(1000);
    m_gap.setSingleShot(true);
    m_gap.setTimerType(Qt::PreciseTimer);
    m_timeout.setSingleShot(true);

    connect(&m_minute, &QTimer::timeout, this, &PumpController::sample);
    connect(&m_refresh, &QTimer::timeout, this, &PumpController::updateClock);
    connect(&m_gap, &QTimer::timeout, this, &PumpController::requestFrame);
    connect(&m_timeout, &QTimer::timeout, this, [this]()
    {
        cancelRound("等待新图像超时");
    });

    connect(&m_collector, &WaterCollector::dataReady, this, &PumpController::onWater);
    connect(&m_camera, &Camera::frameReady, this, &PumpController::onFrame);
    connect(&m_camera, &Camera::errorOccurred, this, [this](const QString &error)
    {
        m_cameraFailed = true;
        qWarning().noquote() << error;
        cancelRound("摄像头异常，详见终端日志");
    });
    connect(&m_detector, &FishDetector::resultReady, this, &PumpController::onResult);
}

void PumpController::start()
{
    m_clock.start();
    m_driver.open();
    m_camera.start(0);
    m_refresh.start();
    sample();
}

bool PumpController::outputOn() const
{
    return m_driver.available() && m_driver.enabled();
}

void PumpController::startMinute()
{
    m_nextSample = m_clock.elapsed() + SampleMs;
    m_minute.start();
}

void PumpController::sample()
{
    // 任何跨过新采集周期的旧任务都不能参与新一轮投票。
    if (m_phase != Phase::Idle)
        cancelRound("上一轮采集或推理超时");

    const qint64 now = m_clock.elapsed();
    startMinute();
    m_roundStart = now;
    m_due = !outputOn() || now >= m_nextReview;
    if (m_due)
        m_nextReview = now + (outputOn() ? PumpReviewMs : SampleMs);

    m_frames = 0;
    m_votes = 0;
    m_incomplete = 0;
    m_phase = Phase::Water;
    updateClock();
    if (!m_collector.collect())
        cancelRound("串口仍在采集");
}

bool PumpController::validWater() const
{
    if (!m_water.doData.temperatureValid() || !m_water.doData.oxygenValid() ||
        !m_water.phData.isValid() || !m_water.doReadAt.isValid() ||
        !m_water.phReadAt.isValid())
        return false;

    const QDateTime now = QDateTime::currentDateTime();
    const qint64 ageDo = m_water.doReadAt.msecsTo(now);
    const qint64 agePh = m_water.phReadAt.msecsTo(now);
    return ageDo >= 0 && ageDo < MaxRoundMs && agePh >= 0 && agePh < MaxRoundMs;
}

void PumpController::onWater(const WaterData &water)
{
    if (m_phase != Phase::Water)
        return;

    m_water = water;
    emit waterReady(water);
    if (m_cameraFailed)
    {
        cancelRound("摄像头异常，详见终端日志");
        return;
    }
    requestFrame();
}

void PumpController::requestFrame()
{
    m_phase = Phase::Frame;
    m_timeout.start(FrameTimeoutMs);
    m_camera.requestFrame();
}

void PumpController::onFrame(const QImage &image)
{
    if (m_phase != Phase::Frame)
        return;
    m_timeout.stop();
    const QDateTime time = QDateTime::currentDateTime();
    m_frameStart = m_clock.elapsed();
    const bool valid = validWater() && m_frameStart - m_roundStart < MaxRoundMs;

    if (!m_due || !valid)
    {
        // 增氧期间的普通分钟只更新原图，旧检测框不能覆盖新画面。
        emit imageReady(image, time, false);
        if (!valid)
        {
            cancelRound("水质数据无效或过期");
            return;
        }

        m_phase = Phase::Idle;
        setStatus("已更新水质和原图，等待下次增氧复判");
        return;
    }

    m_pendingImage = image;
    m_pendingTime = time;
    m_phase = Phase::Inference;
    if (!m_detector.detect(image, m_water, time))
    {
        cancelRound("模型仍在忙，跳过本轮");
        return;
    }

    setStatus(QString("正在推理第 %1 帧").arg(m_frames + 1));
}

void PumpController::onResult(const DetectionResult &result)
{
    if (m_phase != Phase::Inference)
        return;

    if (!result.error.isEmpty())
    {
        qWarning().noquote() << result.error;
        cancelRound("模型推理失败，详见终端日志");
        return;
    }
    if (m_clock.elapsed() - m_roundStart >= MaxRoundMs || !validWater())
    {
        cancelRound("本轮推理或水质数据已超时");
        return;
    }

    m_pendingImage = QImage();
    emit imageReady(result.image, result.frameTime, true);
    emit detectionReady(result);
    if (result.total() == 0 || result.total() > FishCount)
    {
        cancelRound(result.total() == 0 ? "未检测到鱼" : "检测总数超过养殖数量");
        return;
    }

    ++m_frames;
    const int h = result.hypoxiaCount;
    const bool startVote = 100 * h > StartPercent * FishCount;
    const bool low = 100 * h < StopPercent * FishCount;
    const int unseen = FishCount - result.total();
    // 停泵前保守计入未检出的鱼，避免鱼群下潜或遮挡被误判为恢复。
    const bool stopVote = low && 100 * (h + unseen) < StopPercent * FishCount;

    if (outputOn() && low && !stopVote)
        ++m_incomplete;
    if (outputOn() ? stopVote : startVote)
        ++m_votes;

    qInfo().noquote() << result.frameTime.toString("HH:mm:ss")
        << "第" << m_frames << "帧，正常" << result.normalCount
        << "缺氧" << h << "养殖总数" << FishCount
        << "缺氧比例" << 100.0 * h / FishCount << "%"
        << "耗时" << result.elapsedMs << "ms，水温/DO/pH"
        << m_water.doData.temperatureC << m_water.doData.oxygenMgL << m_water.phData.ph;

    if (!m_driver.available())
    {
        cancelRound("GPIO 不可用，仅监测");
        return;
    }

    // 关泵时只有首帧超过阈值才补两帧。开泵复判固定取三帧。
    if (!outputOn() && m_frames == 1 && !startVote)
    {
        m_phase = Phase::Idle;
        m_due = false;
        setStatus("首帧未超过 50%，保持关泵");
        return;
    }
    if (m_frames == 3)
    {
        decide();
        return;
    }

    m_phase = Phase::Gap;
    const qint64 elapsed = m_clock.elapsed() - m_frameStart;
    m_gap.start(int(qMax<qint64>(0, ConfirmGapMs - elapsed)));
    setStatus(QString("%1确认 · 已采 %2/3 帧 · %3 票")
              .arg(outputOn() ? "停泵" : "开泵").arg(m_frames).arg(m_votes));
}

void PumpController::decide()
{
    const bool wasOn = outputOn();
    m_phase = Phase::Idle;
    m_due = false;
    QString outcome;
    if (m_votes >= 2)
    {
        if (!m_driver.setEnabled(!wasOn))
        {
            m_nextReview = m_nextSample;
            setStatus("GPIO 写入失败，输出未知，请检查设备");
            updateClock();
            return;
        }

        // 从实际写入成功开始计时，确认帧耗时不抵扣 10 分钟运行期。
        m_lastSwitch = m_clock.elapsed();
        m_nextReview = m_lastSwitch + (outputOn() ? PumpReviewMs : SampleMs);
        startMinute();
        outcome = outputOn() ? "已发出开泵指令" : "已发出停泵指令";
    }
    else if (wasOn)
    {
        // 三帧均有效但未通过停泵确认，始终保留下一次 10 分钟复判。
        outcome = m_incomplete > 0
            ? "正常鱼可见数量不足，继续增氧，10 分钟后复判"
            : "继续增氧，10 分钟后复判";
    }
    else
    {
        outcome = "保持关泵";
    }

    setStatus(QString("%1确认 %2/3 票 · %3")
              .arg(wasOn ? "停泵" : "开泵").arg(m_votes).arg(outcome));
    updateClock();
}

void PumpController::cancelRound(const QString &reason)
{
    if (!m_pendingImage.isNull())
    {
        emit imageReady(m_pendingImage, m_pendingTime, false);
        m_pendingImage = QImage();
    }
    m_gap.stop();
    m_timeout.stop();
    m_phase = Phase::Idle;
    if (m_due)
        m_nextReview = m_nextSample;
    m_due = false;
    setStatus(reason + "，本轮不改变控制输出");
    updateClock();
}

void PumpController::setStatus(const QString &message)
{
    qInfo().noquote() << message;
    emit statusChanged(message);
}

void PumpController::updateClock()
{
    const qint64 now = m_clock.elapsed();
    const qint64 remaining = qMax<qint64>(0, m_nextReview - now);
    const QString next = m_due && m_phase != Phase::Idle
        ? QStringLiteral("本轮进行中")
        : duration((remaining + 999) / 1000);

    QString output;
    if (!m_driver.available())
        output = "GPIO12 未知 · " + m_driver.error();
    else
        output = outputOn() ? "已开启 · GPIO12 HIGH" : "已关闭 · GPIO12 LOW";

    const QString runtime = m_driver.available()
        ? duration((now - m_lastSwitch) / 1000) : QStringLiteral("--:--");

    const QString timing = QString("当前状态持续 %1\n推理周期 %2 分钟    下次推理 %3")
                           .arg(runtime).arg((outputOn() ? PumpReviewMs : SampleMs) / 60000)
                           .arg(next);
    emit pumpChanged(output, timing);
}
