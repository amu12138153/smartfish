#include "watercollector.h"

#include <QtConcurrent>
#include <QThread>

WaterCollector::WaterCollector(
    const QString &port,
    QObject *parent
)
    : QObject(parent),
      m_bus(port.toStdString(), 4800),
      m_doSensor(m_bus, 0x01),
      m_phSensor(m_bus, 0x02)
{
    qRegisterMetaType<WaterData>("WaterData");

    m_timer.setInterval(5000);

    connect(
        &m_timer,
        &QTimer::timeout,
        this,
        &WaterCollector::collect
    );

    connect(
        &m_watcher,
        &QFutureWatcher<WaterData>::finished,
        this,
        [this]()
        {
            m_busy = false;

            if (m_running)
            {
                emit dataReady(m_watcher.result());
            }
        }
    );
}

WaterCollector::~WaterCollector()
{
    stop();
}

bool WaterCollector::start()
{
    if (m_running)
    {
        return true;
    }

    if (!m_bus.open())
    {
        return false;
    }

    m_running = true;

    m_timer.start();

    // 启动后立即采集一次
    collect();

    return true;
}

void WaterCollector::stop()
{
    m_running = false;

    m_timer.stop();

    // 等待当前采集结束，再释放串口
    if (m_busy)
    {
        m_watcher.waitForFinished();
    }

    m_busy = false;

    m_bus.close();
}

void WaterCollector::collect()
{
    if (!m_running || m_busy)
    {
        return;
    }

    m_busy = true;

    // 串口读取在后台任务中执行
    m_watcher.setFuture(
        QtConcurrent::run(
            [this]()
            {
                WaterData data;

                // 读取01号探头的溶解氧和水温
                data.doData = m_doSensor.read();

                if (data.doData.received)
                {
                    data.doReadAt =
                        QDateTime::currentDateTime();
                }

                QThread::msleep(20);

                // 读取02号探头的pH
                data.phData = m_phSensor.read();

                if (data.phData.received)
                {
                    data.phReadAt =
                        QDateTime::currentDateTime();
                }

                return data;
            }
        )
    );
}