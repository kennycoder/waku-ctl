#include "serial_port.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <setupapi.h>
#include <devguid.h>

#include <algorithm>
#include <cctype>
#include <string>

namespace waku {

namespace {

std::string toUpperAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}

std::string formatWinError(DWORD err) {
    LPSTR msgBuf = nullptr;
    DWORD len = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPSTR>(&msgBuf), 0, nullptr);
    std::string result = len && msgBuf ? std::string(msgBuf, len) : ("Win32 error " + std::to_string(err));
    if (msgBuf) LocalFree(msgBuf);
    while (!result.empty() && (result.back() == '\r' || result.back() == '\n')) result.pop_back();
    return result;
}

class WindowsSerialPort final : public SerialPort {
public:
    ~WindowsSerialPort() override { close(); }

    bool open(const std::string& portName, int baudRate, std::string& errOut) override {
        close();
        std::wstring fullPath = utf8ToWide("\\\\.\\" + portName);
        handle_ = CreateFileW(fullPath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) {
            errOut = formatWinError(GetLastError());
            return false;
        }

        DCB dcb{};
        dcb.DCBlength = sizeof(dcb);
        if (!GetCommState(handle_, &dcb)) {
            errOut = formatWinError(GetLastError());
            close();
            return false;
        }

        dcb.BaudRate = static_cast<DWORD>(baudRate);
        dcb.ByteSize = 8;
        dcb.Parity = NOPARITY;
        dcb.StopBits = ONESTOPBIT;
        dcb.fBinary = TRUE;
        dcb.fParity = FALSE;
        dcb.fDtrControl = DTR_CONTROL_ENABLE;
        dcb.fRtsControl = RTS_CONTROL_ENABLE;

        if (!SetCommState(handle_, &dcb)) {
            errOut = formatWinError(GetLastError());
            close();
            return false;
        }

        setTimeouts(500);
        return true;
    }

    void close() override {
        if (handle_ != INVALID_HANDLE_VALUE) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
    }

    bool isOpen() const override { return handle_ != INVALID_HANDLE_VALUE; }

    int read(char* buf, std::size_t maxLen, int timeoutMs, std::string& errOut) override {
        if (handle_ == INVALID_HANDLE_VALUE) {
            errOut = "Port not open";
            return -1;
        }
        if (timeoutMs != lastTimeoutMs_) {
            setTimeouts(timeoutMs);
        }
        DWORD bytesRead = 0;
        if (!ReadFile(handle_, buf, static_cast<DWORD>(maxLen), &bytesRead, nullptr)) {
            errOut = formatWinError(GetLastError());
            return -1;
        }
        return static_cast<int>(bytesRead);
    }

    int write(const char* data, std::size_t len, std::string& errOut) override {
        if (handle_ == INVALID_HANDLE_VALUE) {
            errOut = "Port not open";
            return -1;
        }
        DWORD bytesWritten = 0;
        if (!WriteFile(handle_, data, static_cast<DWORD>(len), &bytesWritten, nullptr)) {
            errOut = formatWinError(GetLastError());
            return -1;
        }
        return static_cast<int>(bytesWritten);
    }

    bool setDTR(bool high) override {
        if (handle_ == INVALID_HANDLE_VALUE) return false;
        return EscapeCommFunction(handle_, high ? SETDTR : CLRDTR) != 0;
    }

    bool setRTS(bool high) override {
        if (handle_ == INVALID_HANDLE_VALUE) return false;
        return EscapeCommFunction(handle_, high ? SETRTS : CLRRTS) != 0;
    }

private:
    void setTimeouts(int timeoutMs) {
        COMMTIMEOUTS to{};
        to.ReadIntervalTimeout = MAXDWORD;
        to.ReadTotalTimeoutMultiplier = MAXDWORD;
        to.ReadTotalTimeoutConstant = static_cast<DWORD>(timeoutMs);
        to.WriteTotalTimeoutMultiplier = 0;
        to.WriteTotalTimeoutConstant = 500;
        SetCommTimeouts(handle_, &to);
        lastTimeoutMs_ = timeoutMs;
    }

    HANDLE handle_ = INVALID_HANDLE_VALUE;
    int lastTimeoutMs_ = -1;
};

} // namespace

std::unique_ptr<SerialPort> createSerialPort() {
    return std::make_unique<WindowsSerialPort>();
}

std::string findDevicePort(const std::string& vid, const std::string& pid, std::string& errOut) {
    HDEVINFO devInfo = SetupDiGetClassDevsW(&GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if (devInfo == INVALID_HANDLE_VALUE) {
        errOut = formatWinError(GetLastError());
        return {};
    }

    std::string needle = "VID_" + toUpperAscii(vid) + "&PID_" + toUpperAscii(pid);
    SP_DEVINFO_DATA devData{};
    devData.cbSize = sizeof(devData);

    std::string foundPort;
    for (DWORD i = 0; SetupDiEnumDeviceInfo(devInfo, i, &devData); ++i) {
        wchar_t hwId[512]{};
        if (SetupDiGetDeviceRegistryPropertyW(devInfo, &devData, SPDRP_HARDWAREID, nullptr,
                                              reinterpret_cast<PBYTE>(hwId), sizeof(hwId), nullptr)) {
            std::string hwIdStr = toUpperAscii(wideToUtf8(hwId));
            if (hwIdStr.find(needle) != std::string::npos) {
                HKEY hKey = SetupDiOpenDevRegKey(devInfo, &devData, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
                if (hKey != INVALID_HANDLE_VALUE) {
                    wchar_t portName[64]{};
                    DWORD sz = sizeof(portName);
                    if (RegQueryValueExW(hKey, L"PortName", nullptr, nullptr,
                                         reinterpret_cast<LPBYTE>(portName), &sz) == ERROR_SUCCESS) {
                        foundPort = wideToUtf8(portName);
                    }
                    RegCloseKey(hKey);
                }
                if (!foundPort.empty()) break;
            }
        }
    }

    SetupDiDestroyDeviceInfoList(devInfo);
    if (foundPort.empty()) {
        errOut = "waku controller device with VID " + vid + " and PID " + pid + " not found";
    }
    return foundPort;
}

} // namespace waku
