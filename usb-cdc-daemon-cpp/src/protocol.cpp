#include "protocol.hpp"
#include "platform/registry.hpp"
#include <fstream>
#include <iostream>

namespace waku {

void JsonStreamExtractor::feed(const char* data, std::size_t len) {
    buffer_.append(data, len);
}

void JsonStreamExtractor::clear() {
    buffer_.clear();
}

std::vector<std::string> JsonStreamExtractor::takeObjects() {
    std::vector<std::string> results;

    while (true) {
        auto startIdx = buffer_.find('{');
        if (startIdx == std::string::npos) {
            buffer_.clear();
            break;
        }

        int depth = 0;
        bool inString = false;
        bool escaped = false;
        std::size_t endIdx = std::string::npos;

        for (std::size_t i = startIdx; i < buffer_.size(); ++i) {
            char c = buffer_[i];
            if (inString) {
                if (escaped) {
                    escaped = false;
                } else if (c == '\\') {
                    escaped = true;
                } else if (c == '"') {
                    inString = false;
                }
                continue;
            }
            if (c == '"') {
                inString = true;
            } else if (c == '{') {
                ++depth;
            } else if (c == '}') {
                --depth;
                if (depth == 0) {
                    endIdx = i;
                    break;
                }
            }
        }

        if (endIdx != std::string::npos) {
            results.push_back(buffer_.substr(startIdx, endIdx - startIdx + 1));
            buffer_.erase(0, endIdx + 1);
        } else {
            if (startIdx > 0) {
                buffer_.erase(0, startIdx);
            }
            break;
        }
    }

    return results;
}

void dispatchJsonMessage(const std::string& jsonStr, AppState& state) {
    nlohmann::json doc;
    try {
        doc = nlohmann::json::parse(jsonStr);
    } catch (const std::exception& e) {
        std::cerr << "Error parsing JSON: " << e.what() << "\n";
        return;
    }

    if (!doc.is_object()) {
        return;
    }

    // 1. Telemetry event
    if (doc.contains("event") && doc["event"].is_string() && !doc["event"].get<std::string>().empty()) {
        TelemetryData td = doc.get<TelemetryData>();
        {
            std::lock_guard<std::mutex> lock(state.dataMutex);
            for (auto& row : state.sensorData) {
                row.value = formatSensorValue(row.subKeyName, td);
                if (row.subKeyName.find("Temp") != std::string::npos) {
                    row.unit = getTempUnit(td);
                }
            }
        }
        updateRegistry(td);
        return;
    }

    // 2. RGB settings (keys starting with "LED_")
    bool hasLed = false;
    for (auto it = doc.begin(); it != doc.end(); ++it) {
        if (it.key().rfind("LED_", 0) == 0 && it.value().is_object()) {
            hasLed = true;
            break;
        }
    }
    if (hasLed) {
        std::lock_guard<std::mutex> lock(state.rgbMutex);
        for (auto it = doc.begin(); it != doc.end(); ++it) {
            if (it.key().rfind("LED_", 0) == 0 && it.value().is_object()) {
                state.rgbSettings[it.key()] = it.value().get<LedSettings>();
            }
        }
        ++state.rgbVersion;
        return;
    }

    // 3. Fan curves/configs (keys starting with "FAN_")
    bool hasFan = false;
    for (auto it = doc.begin(); it != doc.end(); ++it) {
        if (it.key().rfind("FAN_", 0) == 0 && it.value().is_object()) {
            hasFan = true;
            break;
        }
    }
    if (hasFan) {
        std::lock_guard<std::mutex> lock(state.fanMutex);
        for (auto it = doc.begin(); it != doc.end(); ++it) {
            if (it.key().rfind("FAN_", 0) == 0 && it.value().is_object()) {
                state.fanConfigs[it.key()] = it.value().get<FanConfig>();
            }
        }
        ++state.fanVersion;
        return;
    }

    // 4. WiFi Networks scan response
    if (doc.contains("networks") && doc["networks"].is_array()) {
        {
            std::lock_guard<std::mutex> lock(state.networksMutex);
            state.networks = doc["networks"].get<std::vector<std::string>>();
            state.waitingForNetworks = false;
            state.networksScanTimedOut = false;
            ++state.networksVersion;
        }
        return;
    }

    // 5. Device Settings
    if (doc.contains("ssid")) {
        Settings s = doc.get<Settings>();
        {
            std::lock_guard<std::mutex> lock(state.settingsMutex);
            state.currentSettings = s;
            ++state.settingsVersion;
        }
        {
            std::lock_guard<std::mutex> lock(state.overlayMutex);
            state.setupOverlayVisible = !s.setupDone;
        }
        if (!s.setupDone && !state.isWaitingForNetworksScan()) {
            std::lock_guard<std::mutex> lock(state.networksMutex);
            if (state.networks.empty()) {
                // Trigger initial WiFi scan for setup wizard
                state.waitingForNetworks = true;
                state.networksScanTimedOut = false;
                state.networksScanStart = std::chrono::steady_clock::now();
                std::lock_guard<std::mutex> cmdLock(state.cmdMutex);
                state.commandQueue.push_back("networks");
            }
        }
        return;
    }

    // 6. Available Sensors list
    if (doc.contains("sensors") && doc["sensors"].is_array()) {
        std::lock_guard<std::mutex> lock(state.sensorsMutex);
        auto list = doc["sensors"].get<std::vector<std::string>>();
        if (!list.empty()) {
            state.availableSensors = std::move(list);
            ++state.sensorsVersion;
        }
        return;
    }

    // 7. Backup payload ("settings", "fans", "rgb")
    if (doc.contains("settings") && doc.contains("fans") && doc.contains("rgb")) {
        std::lock_guard<std::mutex> lock(state.backupMutex);
        if (state.backupInProgress && !state.pendingBackupPath.empty()) {
            std::ofstream ofs(state.pendingBackupPath, std::ios::binary | std::ios::trunc);
            if (ofs) {
                ofs.write(jsonStr.data(), static_cast<std::streamsize>(jsonStr.size()));
                state.backupStatusMessage = "Backup saved successfully to " + state.pendingBackupPath;
            } else {
                state.backupStatusMessage = "Failed to write backup file: " + state.pendingBackupPath;
            }
            state.backupInProgress = false;
            state.pendingBackupPath.clear();
        }
        return;
    }
}

} // namespace waku
