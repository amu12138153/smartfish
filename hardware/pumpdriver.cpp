#include "pumpdriver.h"
#include "../config/systemconfig.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QStringList>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace
{
bool writeLine(int line, bool enabled)
{
    gpio_v2_line_values values = {};
    // 位掩码对应本次仅请求的一条线，在请求中的序号为 0。
    values.mask = 1;
    values.bits = enabled ? 1 : 0;
    return ::ioctl(line, GPIO_V2_LINE_SET_VALUES_IOCTL, &values) == 0;
}
}

PumpDriver::~PumpDriver()
{
    if (m_line < 0)
        return;

    if (!writeLine(m_line, false))
        qWarning() << "退出时 GPIO12 置低失败" << std::strerror(errno);
    ::close(m_line);
}

bool PumpDriver::fail(const QString &reason)
{
    m_error = reason;
    qWarning().noquote() << "GPIO12 控制不可用，输出未知：" << reason;
    return false;
}

bool PumpDriver::open()
{
    if (m_line >= 0)
        return available();

    // 不依赖 gpiochip 编号。只接受树莓派 5 排针所在的 RP1 控制器。
    const QDir dev("/dev");
    const QStringList chips = dev.entryList(
        QStringList() << "gpiochip*", QDir::System | QDir::Files | QDir::NoSymLinks);
    int openError = 0;
    for (const QString &name : chips)
    {
        const QByteArray path = QFile::encodeName(dev.filePath(name));
        const int chip = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
        if (chip < 0)
        {
            openError = errno;
            continue;
        }

        gpiochip_info info = {};
        if (::ioctl(chip, GPIO_GET_CHIPINFO_IOCTL, &info) != 0 ||
            std::strcmp(info.label, "pinctrl-rp1") != 0 ||
            info.lines <= static_cast<unsigned>(SystemConfig::PumpGpio))
        {
            ::close(chip);
            continue;
        }

        gpio_v2_line_request request = {};
        request.offsets[0] = SystemConfig::PumpGpio;
        request.num_lines = 1;
        std::snprintf(request.consumer, sizeof(request.consumer), "FishMonitor");
        request.config.flags = GPIO_V2_LINE_FLAG_OUTPUT;
        request.config.num_attrs = 1;
        request.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
        request.config.attrs[0].attr.values = 0;
        request.config.attrs[0].mask = 1;

        const int rc = ::ioctl(chip, GPIO_V2_GET_LINE_IOCTL, &request);
        const int saved = errno;
        ::close(chip);
        if (rc < 0)
            return fail(QString::fromLocal8Bit(std::strerror(saved)));

        m_line = request.fd;
        m_enabled = false;
        m_error.clear();
        qInfo() << name << "GPIO12 LOW，水泵控制已关闭";
        return true;
    }

    return fail(openError ? QString::fromLocal8Bit(std::strerror(openError))
                          : QStringLiteral("未找到 pinctrl-rp1"));
}

bool PumpDriver::setEnabled(bool enabled)
{
    if (!available())
        return false;
    if (enabled == m_enabled)
        return true;
    if (!writeLine(m_line, enabled))
        return fail(QString::fromLocal8Bit(std::strerror(errno)));

    m_enabled = enabled;
    qInfo() << (enabled ? "GPIO12 HIGH，水泵控制已开启"
                        : "GPIO12 LOW，水泵控制已关闭");
    return true;
}
