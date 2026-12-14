#include "modbusbus.h"

#include <iostream>
#include <cerrno>

// ========================================
// 构造函数
// ========================================

ModbusBus::ModbusBus(
    const std::string &port,
    int baudRate
)
    : m_port(port),
      m_baudRate(baudRate),
      m_ctx(nullptr),
      m_isOpen(false)
{
}


// ========================================
// 析构函数
// ========================================

ModbusBus::~ModbusBus()
{
    close();
}


// ========================================
// 打开串口
// ========================================

bool ModbusBus::open()
{
    // 避免重复打开
    if (m_isOpen)
    {
        return true;
    }

    // 创建Modbus RTU对象
    m_ctx = modbus_new_rtu(
        m_port.c_str(),
        m_baudRate,
        'N',
        8,
        1
    );

    if (m_ctx == nullptr)
    {
        std::cerr << "创建Modbus对象失败"
                  << std::endl;

        return false;
    }

    // 设置响应超时时间为1秒
    if (modbus_set_response_timeout(m_ctx, 1, 0) == -1)
    {
        int error = errno;

        std::cerr << "设置超时时间失败："
                  << modbus_strerror(error)
                  << std::endl;

        close();

        return false;
    }

    // 打开串口
    if (modbus_connect(m_ctx) == -1)
    {
        int error = errno;

        std::cerr << "串口打开失败："
                  << modbus_strerror(error)
                  << std::endl;

        close();

        return false;
    }

    m_isOpen = true;

    std::cout << "串口打开成功："
              << m_port
              << std::endl;

    return true;
}


// ========================================
// 关闭串口
// ========================================

void ModbusBus::close()
{
    if (m_ctx != nullptr)
    {
        if (m_isOpen)
        {
            modbus_close(m_ctx);
        }

        modbus_free(m_ctx);

        m_ctx = nullptr;
    }

    m_isOpen = false;
}


// ========================================
// 判断串口状态
// ========================================

bool ModbusBus::isOpen() const
{
    return m_isOpen;
}


// ========================================
// 读取保持寄存器
// ========================================

std::vector<uint16_t> ModbusBus::readRegisters(
    int slaveAddress,
    int startAddress,
    int count
)
{
    // 检查串口状态
    if (!m_isOpen || m_ctx == nullptr)
    {
        std::cerr << "串口尚未打开"
                  << std::endl;

        return {};
    }

    // 检查读取参数
    if (slaveAddress < 1 ||
        slaveAddress > 247 ||
        count <= 0 ||
        count > MODBUS_MAX_READ_REGISTERS ||
        startAddress < 0 ||
        startAddress > 65536 - count)
    {
        std::cerr << "寄存器读取参数错误"
                  << std::endl;

        return {};
    }

    // 设置从站地址
    if (modbus_set_slave(m_ctx, slaveAddress) == -1)
    {
        int error = errno;

        std::cerr << "设置从站地址失败："
                  << modbus_strerror(error)
                  << std::endl;

        return {};
    }

    // 创建接收数据的容器
    std::vector<uint16_t> registers(count);

    // 读取寄存器
    int result = modbus_read_registers(
        m_ctx,
        startAddress,
        count,
        registers.data()
    );

    if (result == -1)
    {
        int error = errno;

        std::cerr << "设备地址："
                  << slaveAddress
                  << " 读取失败："
                  << modbus_strerror(error)
                  << std::endl;

        return {};
    }

    if (result != count)
    {
        std::cerr << "返回寄存器数量异常"
                  << std::endl;

        return {};
    }

    return registers;
}