#ifndef WATERCOLLECTOR_H
#define WATERCOLLECTOR_H

#include <QObject>
#include <QString>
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

    bool collect();
    void stop();

signals:
    void dataReady(const WaterData &data);

private:

    ModbusBus m_bus;

    DoSensor m_doSensor;
    PhSensor m_phSensor;

    QFutureWatcher<WaterData> m_watcher;

    bool m_running = false;
    bool m_busy = false;
};

#endif // WATERCOLLECTOR_H
