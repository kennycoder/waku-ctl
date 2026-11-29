#include "registry.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>

namespace waku {

namespace {

constexpr const wchar_t* kRegistryKey = L"Software\\HWiNFO64\\Sensors\\Custom\\WaKu Controller";

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

void setRegStr(HKEY key, const wchar_t* name, const std::wstring& val) {
    DWORD bytes = static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t));
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()), bytes);
}

struct RegSensorMeta {
    const char* subKey;
    const wchar_t* displayName;
    const char* defaultUnit;
};

constexpr RegSensorMeta kSensors[] = {
    {"Temp0",   L"Temperature sensor 0",         "°C"},
    {"Temp1",   L"Temperature sensor 1",         "°C"},
    {"Temp2",   L"Temperature sensor 2",         "°C"},
    {"DTemp12", L"Temperature sensor delta 1-2", "°C"},
    {"DTemp13", L"Temperature sensor delta 1-3", "°C"},
    {"DTemp23", L"Temperature sensor delta 2-3", "°C"},
    {"Fan0",    L"Fan Pump Speed",               "RPM"},
    {"Fan1",    L"Fan 1 Speed",                  "RPM"},
    {"Fan2",    L"Fan 2 Speed",                  "RPM"},
    {"Fan3",    L"Fan 3 Speed",                  "RPM"},
};

} // namespace

void updateRegistry(const TelemetryData& telemetry) {
    HKEY mainKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegistryKey, 0, nullptr, 0,
                        KEY_CREATE_SUB_KEY | KEY_SET_VALUE, nullptr, &mainKey, nullptr) != ERROR_SUCCESS) {
        return;
    }

    for (const auto& s : kSensors) {
        std::wstring subKeyW = utf8ToWide(s.subKey);
        HKEY sensorKey = nullptr;
        if (RegCreateKeyExW(mainKey, subKeyW.c_str(), 0, nullptr, 0,
                            KEY_SET_VALUE, nullptr, &sensorKey, nullptr) != ERROR_SUCCESS) {
            continue;
        }

        std::string valueStr = formatSensorValue(s.subKey, telemetry);
        std::string unitStr = s.defaultUnit;
        if (std::string(s.subKey) == "Temp0" || std::string(s.subKey) == "Temp1" || std::string(s.subKey) == "Temp2") {
            unitStr = getTempUnit(telemetry);
        }

        setRegStr(sensorKey, L"Name", s.displayName);
        setRegStr(sensorKey, L"Value", utf8ToWide(valueStr));
        setRegStr(sensorKey, L"Unit", utf8ToWide(unitStr));
        RegCloseKey(sensorKey);
    }

    RegCloseKey(mainKey);
}

void clearRegistry() {
    TelemetryData zero;
    updateRegistry(zero);
}

} // namespace waku
