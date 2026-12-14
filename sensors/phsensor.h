#ifndef PHSENSOR_H
#define PHSENSOR_H

#include <limits>

class ModbusBus;

class PhSensor
{
public:
    // 一次pH采集结果
    struct Reading
    {
        bool received = false;

        float ph =
            std::numeric_limits<float>::quiet_NaN();

        bool isValid() const;
    };

    explicit PhSensor(
        ModbusBus &bus,
        int address = 0x02
    );

    Reading read();

private:
    ModbusBus &m_bus;
    int m_address;
};

#endif // PHSENSOR_H