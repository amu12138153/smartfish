#ifndef WATERCOLLECTOR_H
#define WATERCOLLECTOR_H

#include <QObject>
#include <QString>
#include <QTimer>
#include <QFutureWatcher>

#include "../communication/modbusbus.h"
#include "../data/waterdata.h"

class WaterCollector : public QObject
{
    Q_OBJECT

public:
    explicit WaterCollector(
        const QString &port,
        QObject *parent = nullptr
    );

    ~WaterCollector() override;

    bool start();
    void stop();

signals:
    void dataReady(const WaterData &data);

private:
    void collect();

    ModbusBus m_bus;

    DoSensor m_doSensor;
    PhSensor m_phSensor;

    QTimer m_timer;
    QFutureWatcher<WaterData> m_watcher;

    bool m_running = false;
    bool m_busy = false;
};

#endif // WATERCOLLECTOR_H