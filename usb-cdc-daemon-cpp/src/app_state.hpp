#pragma once

#include "models.hpp"
#include <atomic>
#include <chrono>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace waku {

struct AppState {
    // Telemetry display rows
    std::mutex dataMutex;
    std::vector<SensorDisplay> sensorData = makeDefaultSensorDisplays();

    // Device Settings (authoritative from device + dirty flag for UI sync)
    std::mutex settingsMutex;
    Settings currentSettings;
    uint64_t settingsVersion = 0;

    // RGB Settings
    std::mutex rgbMutex;
    std::map<std::string, LedSettings> rgbSettings = {
        {"LED_0", LedSettings{0, 10, 0xFF0000, 0x00FF00, 10}},
        {"LED_1", LedSettings{0, 10, 0x0000FF, 0xFFFF00, 10}},
    };
    uint64_t rgbVersion = 0;

    // Fan Configs
    std::mutex fanMutex;
    std::map<std::string, FanConfig> fanConfigs = {
        {"FAN_0", FanConfig{}},
        {"FAN_1", FanConfig{}},
        {"FAN_2", FanConfig{}},
        {"FAN_3", FanConfig{}},
    };
    uint64_t fanVersion = 0;

    // Available temperature sensors
    std::mutex sensorsMutex;
    std::vector<std::string> availableSensors = {"Sensor 0", "Sensor 1", "Sensor 2"};
    uint64_t sensorsVersion = 0;

    // WiFi networks scan
    std::mutex networksMutex;
    std::vector<std::string> networks;
    bool waitingForNetworks = false;
    bool networksScanTimedOut = false;
    std::chrono::steady_clock::time_point networksScanStart;
    uint64_t networksVersion = 0;

    // Connection & Setup overlays
    std::mutex overlayMutex;
    bool connected = false;
    std::string overlayMessage = "Establishing connection to waku-ctl, please wait...";
    bool setupOverlayVisible = false;

    // Pending Backup
    std::mutex backupMutex;
    std::string pendingBackupPath;
    bool backupInProgress = false;
    std::chrono::steady_clock::time_point backupRequestTime;
    std::string backupStatusMessage; // non-empty when completed or failed

    // Outbound command queue (consumed by SerialMonitor)
    std::mutex cmdMutex;
    std::deque<std::string> commandQueue;

    // App lifecycle flags
    std::atomic<bool> quitRequested{false};
    std::atomic<bool> showWindowRequested{false};
    std::atomic<bool> startMinimized{false};

    void enqueueCommand(const std::string& cmd) {
        if (cmd == "networks") {
            std::lock_guard<std::mutex> lock(networksMutex);
            waitingForNetworks = true;
            networksScanTimedOut = false;
            networksScanStart = std::chrono::steady_clock::now();
        }
        std::lock_guard<std::mutex> lock(cmdMutex);
        commandQueue.push_back(cmd);
    }

    bool isWaitingForNetworksScan() {
        std::lock_guard<std::mutex> lock(networksMutex);
        return waitingForNetworks;
    }

    void setWaitingForNetworks(bool waiting) {
        std::lock_guard<std::mutex> lock(networksMutex);
        waitingForNetworks = waiting;
        if (waiting) {
            networksScanTimedOut = false;
            networksScanStart = std::chrono::steady_clock::now();
        }
    }

    // Returns {isWaiting, timedOutNow}
    std::pair<bool, bool> checkNetworksScanWaiting(std::chrono::seconds timeout = std::chrono::seconds(20)) {
        std::lock_guard<std::mutex> lock(networksMutex);
        if (!waitingForNetworks) return {false, false};
        if (std::chrono::steady_clock::now() - networksScanStart > timeout) {
            waitingForNetworks = false;
            networksScanTimedOut = true;
            return {false, true};
        }
        return {true, false};
    }
};

} // namespace waku
