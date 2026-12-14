#ifndef DOSENSOR_H
#define DOSENSOR_H

#include <cstdint>
#include <limits>

// 前向声明通信类
class ModbusBus;

class DoSensor
{
public:

    // 一次采集的数据
    struct Reading
    {
        // 是否成功接收到完整数据
        bool received = false;

        // 溶解氧浓度，单位mg/L
        float oxygenMgL =
            std::numeric_limits<float>::quiet_NaN();

        // 水温，单位℃
        float temperatureC =
            std::numeric_limits<float>::quiet_NaN();

        // 判断溶解氧是否有效
        bool oxygenValid() const;

        // 判断水温是否有效
        bool temperatureValid() const;
    };

    // 构造函数
    explicit DoSensor(
        ModbusBus &bus,
        int address = 0x01
    );

    // 读取传感器数据
    Reading read();

private:

    // 两个16位寄存器转换为32位浮点数
    static float decodeFloat(
        std::uint16_t high,
        std::uint16_t low
    );

private:

    // 共享的RS485通信对象
    ModbusBus &m_bus;

    // 传感器地址
    int m_address;
};

#endif // DOSENSOR_H