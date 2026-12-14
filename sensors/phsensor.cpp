#include "phsensor.h"
#include "../communication/modbusbus.h"

#include <cmath>

// 构造函数
PhSensor::PhSensor(
    ModbusBus &bus,
    int address
)
    : m_bus(bus),
      m_address(address)
{
}

// 读取pH
PhSensor::Reading PhSensor::read()
{
    Reading data;

    // 从0x0000读取一个寄存器
    const auto regs = m_bus.readRegisters(
        m_address,
        0x0000,
        1
    );

    if (regs.size() != 1)
    {
        return data;
    }

    // 寄存器值是实际pH的100倍
    data.ph = regs[0] / 100.0f;

    data.received = true;

    return data;
}

// 判断数据有效性
bool PhSensor::Reading::isValid() const
{
    return received &&
           std::isfinite(ph) &&
           ph >= 0.0f &&
           ph <= 14.0f;
}