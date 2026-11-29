#include "serial_port.hpp"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace waku {

namespace {

std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string readTrimmedFile(const std::filesystem::path& p) {
    std::ifstream ifs(p);
    if (!ifs) return {};
    std::string val;
    std::getline(ifs, val);
    while (!val.empty() && (val.back() == '\r' || val.back() == '\n' || val.back() == ' ')) {
        val.pop_back();
    }
    return val;
}

speed_t mapBaudRate(int baud) {
    switch (baud) {
        case 9600:   return B9600;
        case 19200:  return B19200;
        case 38400:  return B38400;
        case 57600:  return B57600;
        case 115200: return B115200;
        default:     return B115200;
    }
}

class LinuxSerialPort final : public SerialPort {
public:
    ~LinuxSerialPort() override { close(); }

    bool open(const std::string& portName, int baudRate, std::string& errOut) override {
        close();
        fd_ = ::open(portName.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (fd_ < 0) {
            errOut = std::strerror(errno);
            return false;
        }

        struct termios tty {};
        if (::tcgetattr(fd_, &tty) != 0) {
            errOut = std::strerror(errno);
            close();
            return false;
        }

        speed_t speed = mapBaudRate(baudRate);
        ::cfsetospeed(&tty, speed);
        ::cfsetispeed(&tty, speed);

        tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8; // 8 data bits
        tty.c_cflag &= ~PARENB;                     // No parity
        tty.c_cflag &= ~CSTOPB;                     // 1 stop bit
        tty.c_cflag &= ~CRTSCTS;                    // No hardware flow control
        tty.c_cflag |= (CLOCAL | CREAD);

        tty.c_iflag &= ~(IXON | IXOFF | IXANY | IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);
        tty.c_lflag = 0; // Raw input
        tty.c_oflag = 0; // Raw output
        tty.c_cc[VMIN] = 0;
        tty.c_cc[VTIME] = 0;

        if (::tcsetattr(fd_, TCSANOW, &tty) != 0) {
            errOut = std::strerror(errno);
            close();
            return false;
        }
        return true;
    }

    void close() override {
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
    }

    bool isOpen() const override { return fd_ >= 0; }

    int read(char* buf, std::size_t maxLen, int timeoutMs, std::string& errOut) override {
        if (fd_ < 0) {
            errOut = "Port not open";
            return -1;
        }
        struct pollfd pfd {fd_, POLLIN, 0};
        int ret = ::poll(&pfd, 1, timeoutMs);
        if (ret < 0) {
            if (errno == EINTR) return 0;
            errOut = std::strerror(errno);
            return -1;
        }
        if (ret == 0) {
            return 0; // Timeout
        }
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            errOut = "Serial port disconnected";
            return -1;
        }
        ssize_t n = ::read(fd_, buf, maxLen);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;
            errOut = std::strerror(errno);
            return -1;
        }
        return static_cast<int>(n);
    }

    int write(const char* data, std::size_t len, std::string& errOut) override {
        if (fd_ < 0) {
            errOut = "Port not open";
            return -1;
        }
        ssize_t n = ::write(fd_, data, len);
        if (n < 0) {
            errOut = std::strerror(errno);
            return -1;
        }
        return static_cast<int>(n);
    }

    bool setDTR(bool high) override {
        if (fd_ < 0) return false;
        int flag = TIOCM_DTR;
        return ::ioctl(fd_, high ? TIOCMBIS : TIOCMBIC, &flag) == 0;
    }

    bool setRTS(bool high) override {
        if (fd_ < 0) return false;
        int flag = TIOCM_RTS;
        return ::ioctl(fd_, high ? TIOCMBIS : TIOCMBIC, &flag) == 0;
    }

private:
    int fd_ = -1;
};

} // namespace

std::unique_ptr<SerialPort> createSerialPort() {
    return std::make_unique<LinuxSerialPort>();
}

std::string findDevicePort(const std::string& vid, const std::string& pid, std::string& errOut) {
    namespace fs = std::filesystem;
    const std::string targetVid = toLowerAscii(vid);
    const std::string targetPid = toLowerAscii(pid);

    std::error_code ec;
    const fs::path ttyClass("/sys/class/tty");
    if (!fs::exists(ttyClass, ec)) {
        errOut = "sysfs tty directory not found";
        return {};
    }

    for (const auto& entry : fs::directory_iterator(ttyClass, ec)) {
        std::string name = entry.path().filename().string();
        if (name.rfind("ttyACM", 0) != 0 && name.rfind("ttyUSB", 0) != 0) {
            continue;
        }

        fs::path devPath = fs::canonical(entry.path() / "device", ec);
        if (ec) continue;

        // Walk up a couple levels to find idVendor/idProduct on the USB device
        fs::path cur = devPath;
        for (int depth = 0; depth < 4 && !cur.empty(); ++depth) {
            auto v = toLowerAscii(readTrimmedFile(cur / "idVendor"));
            auto p = toLowerAscii(readTrimmedFile(cur / "idProduct"));
            if (!v.empty() && !p.empty()) {
                if (v == targetVid && p == targetPid) {
                    return "/dev/" + name;
                }
                break;
            }
            cur = cur.parent_path();
        }
    }

    errOut = "waku controller device with VID " + vid + " and PID " + pid + " not found";
    return {};
}

} // namespace waku
