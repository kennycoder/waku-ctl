#include "ui_tabs.hpp"
#include "../platform/file_dialog.hpp"
#include "../platform/prefs.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <imgui.h>
#include <string>

namespace waku {

namespace {

struct SettingsEditState {
    bool initialized = false;
    uint64_t syncedVersion = 0;

    char ssid[128]{};
    char password[128]{};
    char hostname[128] = "waku-ctl.local";
    int unitsIdx = 0; // 0 = C, 1 = F
    bool offlineMode = false;
    int fanPassthroughIdx = 4; // 0..3 = FAN_PUMP..FAN_3, 4 = None
    bool screenFlipped = false;
    int currentScreen = 0;
    bool startMinimized = false;

    bool mqttEnable = false;
    char mqttBroker[256]{};
    char mqttTopic[256]{};
    char mqttUser[128]{};
    char mqttPass[128]{};
    char mqttPort[16] = "1883";
    int telItvIdx = 2; // 0=5000, 1=10000, 2=30000, 3=60000

    // Backup/Restore modal state
    bool showBackupModal = false;
    bool showRestoreConfirm = false;
    std::string pendingRestoreJson;
    std::string modalError;
    char manualPath[512] = "waku-ctl-backup.json";
};

void copyStr(char* dst, std::size_t dstSize, const std::string& src) {
    std::snprintf(dst, dstSize, "%s", src.c_str());
}

void syncFromDevice(SettingsEditState& edit, const Settings& s, bool startMin) {
    copyStr(edit.ssid, sizeof(edit.ssid), s.ssid);
    copyStr(edit.password, sizeof(edit.password), s.password);
    copyStr(edit.hostname, sizeof(edit.hostname), s.hostname.empty() ? "waku-ctl.local" : s.hostname);
    edit.unitsIdx = (s.units == "F") ? 1 : 0;
    edit.offlineMode = s.offlineMode;
    edit.fanPassthroughIdx = (s.fanPassthrough >= 0 && s.fanPassthrough <= 3) ? s.fanPassthrough : 4;
    edit.screenFlipped = (s.screenRotation == 2);
    edit.currentScreen = (s.currentScreen >= 0 && s.currentScreen <= 4) ? s.currentScreen : 0;
    edit.startMinimized = startMin;

    edit.mqttEnable = s.mqttEnable;
    copyStr(edit.mqttBroker, sizeof(edit.mqttBroker), s.mqttBroker);
    copyStr(edit.mqttTopic, sizeof(edit.mqttTopic), s.mqttTopic);
    copyStr(edit.mqttUser, sizeof(edit.mqttUser), s.mqttUsername);
    copyStr(edit.mqttPass, sizeof(edit.mqttPass), s.mqttPassword);
    std::snprintf(edit.mqttPort, sizeof(edit.mqttPort), "%d", s.mqttPort > 0 ? s.mqttPort : 1883);

    switch (s.telItv) {
        case 5000:  edit.telItvIdx = 0; break;
        case 10000: edit.telItvIdx = 1; break;
        case 30000: edit.telItvIdx = 2; break;
        case 60000: edit.telItvIdx = 3; break;
        default:    edit.telItvIdx = 2; break;
    }
}

} // namespace

void renderSettingsTab(AppState& state) {
    static SettingsEditState edit;

    {
        std::lock_guard<std::mutex> lock(state.settingsMutex);
        if (!edit.initialized || edit.syncedVersion != state.settingsVersion) {
            syncFromDevice(edit, state.currentSettings, state.startMinimized.load());
            edit.syncedVersion = state.settingsVersion;
            edit.initialized = true;
        }
    }

    ImGui::BeginChild("SettingsScroll", ImVec2(0, -40.0f), false);

    ImGui::TextUnformatted("Device & WiFi");
    ImGui::Separator();
    ImGui::InputText("WiFi Network", edit.ssid, sizeof(edit.ssid));
    ImGui::InputText("WiFi Password", edit.password, sizeof(edit.password), ImGuiInputTextFlags_Password);
    ImGui::InputText("Hostname", edit.hostname, sizeof(edit.hostname));

    const char* unitItems[] = {"C", "F"};
    ImGui::Combo("Units", &edit.unitsIdx, unitItems, 2);
    ImGui::Checkbox("Offline Mode (AP Only)", &edit.offlineMode);

    const char* fanPassItems[] = {"FAN_PUMP", "FAN_1", "FAN_2", "FAN_3", "None"};
    ImGui::Combo("Fan Passthrough", &edit.fanPassthroughIdx, fanPassItems, 5);

    ImGui::Spacing();
    ImGui::TextUnformatted("Display Setup");
    ImGui::Separator();
    ImGui::Checkbox("Flip Display 180°", &edit.screenFlipped);

    const char* screenItems[] = {"Overview", "Temperatures", "Fans", "RGB", "Big Temp"};
    if (ImGui::Combo("Active Screen", &edit.currentScreen, screenItems, 5)) {
        state.enqueueCommand("set-screen " + std::to_string(edit.currentScreen));
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("App Settings");
    ImGui::Separator();
    ImGui::Checkbox("Start Minimized", &edit.startMinimized);

    ImGui::Spacing();
    ImGui::TextUnformatted("MQTT Setup");
    ImGui::Separator();
    ImGui::Checkbox("Enable MQTT", &edit.mqttEnable);

    ImGui::BeginDisabled(!edit.mqttEnable);
    ImGui::InputText("Broker", edit.mqttBroker, sizeof(edit.mqttBroker));
    ImGui::InputText("Topic", edit.mqttTopic, sizeof(edit.mqttTopic));
    ImGui::InputText("Username", edit.mqttUser, sizeof(edit.mqttUser));
    ImGui::InputText("Password", edit.mqttPass, sizeof(edit.mqttPass), ImGuiInputTextFlags_Password);
    ImGui::InputText("Port", edit.mqttPort, sizeof(edit.mqttPort), ImGuiInputTextFlags_CharsDecimal);
    const char* itvItems[] = {"5000", "10000", "30000", "60000"};
    ImGui::Combo("Telemetry Interval (ms)", &edit.telItvIdx, itvItems, 4);
    ImGui::EndDisabled();

    ImGui::EndChild();

    ImGui::Separator();
    if (ImGui::Button("Save Settings")) {
        Settings s;
        s.ssid = edit.ssid;
        s.password = edit.password;
        s.hostname = edit.hostname;
        s.units = (edit.unitsIdx == 1) ? "F" : "C";
        s.offlineMode = edit.offlineMode;
        s.fanPassthrough = (edit.fanPassthroughIdx >= 0 && edit.fanPassthroughIdx <= 3) ? edit.fanPassthroughIdx : -1;
        s.screenRotation = edit.screenFlipped ? 2 : 0;
        s.currentScreen = edit.currentScreen;
        s.mqttEnable = edit.mqttEnable;
        s.mqttBroker = edit.mqttBroker;
        s.mqttTopic = edit.mqttTopic;
        s.mqttUsername = edit.mqttUser;
        s.mqttPassword = edit.mqttPass;
        s.mqttPort = std::atoi(edit.mqttPort);
        constexpr int itvVals[] = {5000, 10000, 30000, 60000};
        s.telItv = itvVals[edit.telItvIdx];
        s.setupDone = true;

        {
            std::lock_guard<std::mutex> lock(state.settingsMutex);
            state.currentSettings = s;
            ++state.settingsVersion;
        }
        state.startMinimized.store(edit.startMinimized);
        savePrefs(AppPrefs{edit.startMinimized});

        nlohmann::json payload = s;
        state.enqueueCommand("save-settings " + payload.dump());
    }
    ImGui::SameLine();
    if (ImGui::Button("Backup / Restore")) {
        edit.showBackupModal = true;
        edit.modalError.clear();
        ImGui::OpenPopup("Backup & Restore");
    }

    // --- Backup & Restore Modal ---
    if (ImGui::BeginPopupModal("Backup & Restore", &edit.showBackupModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        std::string statusMsg;
        bool inProgress = false;
        {
            std::lock_guard<std::mutex> lock(state.backupMutex);
            inProgress = state.backupInProgress;
            statusMsg = state.backupStatusMessage;
        }

        ImGui::InputText("File Path (fallback)", edit.manualPath, sizeof(edit.manualPath));
        ImGui::Spacing();

        if (inProgress) {
            ImGui::TextUnformatted("Downloading backup from device...");
        } else {
            if (ImGui::Button("Save Backup to File")) {
                std::string path = showSaveFileDialog("waku-ctl-backup.json", "JSON");
                if (path.empty()) path = edit.manualPath;
                if (!path.empty()) {
                    {
                        std::lock_guard<std::mutex> lock(state.backupMutex);
                        state.pendingBackupPath = path;
                        state.backupInProgress = true;
                        state.backupRequestTime = std::chrono::steady_clock::now();
                        state.backupStatusMessage.clear();
                    }
                    state.enqueueCommand("backup");
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Restore Backup from File")) {
                std::string path = showOpenFileDialog("JSON");
                if (path.empty()) path = edit.manualPath;
                if (!path.empty()) {
                    std::ifstream ifs(path, std::ios::binary);
                    if (!ifs) {
                        edit.modalError = "Cannot open file: " + path;
                    } else {
                        try {
                            nlohmann::json js;
                            ifs >> js;
                            edit.pendingRestoreJson = js.dump();
                            edit.showRestoreConfirm = true;
                            edit.modalError.clear();
                        } catch (const std::exception& e) {
                            edit.modalError = std::string("Invalid backup JSON: ") + e.what();
                        }
                    }
                }
            }
        }

        if (!statusMsg.empty()) {
            ImGui::Spacing();
            ImGui::TextWrapped("%s", statusMsg.c_str());
        }
        if (!edit.modalError.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", edit.modalError.c_str());
        }

        if (edit.showRestoreConfirm) {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextWrapped("Are you sure you want to restore settings? The device will restart.");
            if (ImGui::Button("Confirm Restore")) {
                state.enqueueCommand("restore " + edit.pendingRestoreJson);
                edit.showRestoreConfirm = false;
                edit.showBackupModal = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) {
                edit.showRestoreConfirm = false;
            }
        }

        ImGui::Spacing();
        if (ImGui::Button("Close")) {
            edit.showBackupModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

} // namespace waku
