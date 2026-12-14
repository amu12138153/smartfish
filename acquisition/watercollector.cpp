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

void WaterCollector::stop()
{
    m_running = false;

    // 等待当前采集结束，再释放串口
    if (m_busy)
    {
        m_watcher.waitForFinished();
    }

    m_busy = false;

    m_bus.close();
}

bool WaterCollector::collect()
{
    if (m_busy)
        return false;

    if (!m_running)
    {
        m_running = m_bus.open();
        if (!m_running)
        {
            emit dataReady(WaterData());
            return true;
        }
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
    return true;
}
