#ifndef PUMPDRIVER_H
#define PUMPDRIVER_H

#include <QString>

// 独占 RP1 的 GPIO12。记录成功下发的电平，不推断机械运行反馈。
class PumpDriver
{
public:
    PumpDriver() = default;
    ~PumpDriver();

    PumpDriver(const PumpDriver &) = delete;
    PumpDriver &operator=(const PumpDriver &) = delete;

    bool open();
    bool setEnabled(bool enabled);
    bool available() const { return m_line >= 0 && m_error.isEmpty(); }
    bool enabled() const { return m_enabled; }
    QString error() const { return m_error; }

private:
    bool fail(const QString &reason);
    int m_line = -1;
    bool m_enabled = false;
    QString m_error;
};

#endif
