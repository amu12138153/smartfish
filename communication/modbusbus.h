#ifndef MODBUSBUS_H
#define MODBUSBUS_H

#include <modbus/modbus.h>
#include <cstdint>
#include <string>
#include <vector>

class ModbusBus
{
public:

    // 构造函数
    explicit ModbusBus(
        const std::string &port = "/dev/ttyUSB0",
        int baudRate = 4800
    );

    // 析构函数
    ~ModbusBus();

    // 禁止复制串口对象
    ModbusBus(const ModbusBus &) = delete;

    ModbusBus &operator=(const ModbusBus &) = delete;

    // 打开串口
    bool open();

    // 关闭串口
    void close();

    // 判断串口是否已经打开
    bool isOpen() const;

    // 读取保持寄存器
    std::vector<uint16_t> readRegisters(
        int slaveAddress,
        int startAddress,
        int count
    );

private:

    // 串口设备名称
    std::string m_port;

    // 波特率
    int m_baudRate;

    // Modbus通信上下文
    modbus_t *m_ctx;

    // 串口打开状态
    bool m_isOpen;
};

#endif // MODBUSBUS_H