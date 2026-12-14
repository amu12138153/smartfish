#include "dosensor.h"
#include "../communication/modbusbus.h"

#include <cmath>
#include <cstring>

// ========================================
// 构造函数
// ========================================

DoSensor::DoSensor(
    ModbusBus &bus,
    int address
)
    : m_bus(bus),
      m_address(address)
{
}


// ========================================
// 将两个16位寄存器转换为32位浮点数
// ========================================

float DoSensor::decodeFloat(
    std::uint16_t high,
    std::uint16_t low
)
{
    // 检查当前平台是否支持IEEE 754单精度浮点数
    static_assert(
        sizeof(float) == sizeof(std::uint32_t) &&
        std::numeric_limits<float>::is_iec559,
        "IEEE 754 float32 required"
    );

    // 高16位左移16位，再与低16位合并
    const std::uint32_t bits =
        (static_cast<std::uint32_t>(high) << 16)
        | low;

    float value;

    // 按浮点数格式解释二进制数据
    std::memcpy(&value, &bits, sizeof(value));

    return value;
}


// ========================================
// 读取溶解氧和水温
// ========================================

DoSensor::Reading DoSensor::read()
{
    // 创建本次采集的数据对象
    Reading data;

    // 从0x0002开始连续读取4个寄存器
    const auto regs = m_bus.readRegisters(
        m_address,
        0x0002,
        4
    );

    // 检查是否成功读取
    if (regs.size() != 4)
    {
        return data;
    }

    // 解析溶解氧浓度
    data.oxygenMgL = decodeFloat(
        regs[0],
        regs[1]
    );

    // 解析水温
    data.temperatureC = decodeFloat(
        regs[2],
        regs[3]
    );

    // 标记通信成功
    data.received = true;

    return data;
}


// ========================================
// 判断溶解氧数据是否有效
// ========================================

bool DoSensor::Reading::oxygenValid() const
{
    return received &&
           std::isfinite(oxygenMgL) &&
           oxygenMgL >= 0.0f &&
           oxygenMgL <= 20.0f;
}


// ========================================
// 判断水温数据是否有
// ========================================

bool DoSensor::Reading::temperatureValid() const
{
    return received &&
           std::isfinite(temperatureC);
}