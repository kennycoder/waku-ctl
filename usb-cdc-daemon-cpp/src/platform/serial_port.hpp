#pragma once

#include <cstddef>
#include <memory>
#include <string>

namespace waku {

class SerialPort {
public:
    virtual ~SerialPort() = default;

    virtual bool open(const std::string& portName, int baudRate, std::string& errOut) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;

    /// Returns bytes read (>0), 0 on timeout, or -1 on error (with errOut set).
    virtual int read(char* buf, std::size_t maxLen, int timeoutMs, std::string& errOut) = 0;
    /// Returns bytes written (>=0), or -1 on error.
    virtual int write(const char* data, std::size_t len, std::string& errOut) = 0;

    virtual bool setDTR(bool high) = 0;
    virtual bool setRTS(bool high) = 0;
};

std::unique_ptr<SerialPort> createSerialPort();
std::string findDevicePort(const std::string& vid, const std::string& pid, std::string& errOut);

} // namespace waku
