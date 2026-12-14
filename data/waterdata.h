#ifndef WATERDATA_H
#define WATERDATA_H

#include <QDateTime>
#include <QMetaType>

#include "../sensors/dosensor.h"
#include "../sensors/phsensor.h"

struct WaterData
{
    DoSensor::Reading doData;
    PhSensor::Reading phData;

    QDateTime doReadAt;
    QDateTime phReadAt;
};

Q_DECLARE_METATYPE(WaterData)

#endif // WATERDATA_H