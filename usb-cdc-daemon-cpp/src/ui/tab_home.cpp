#include "ui_tabs.hpp"
#include <imgui.h>
#include <map>
#include <string>
#include <vector>

namespace waku {

namespace {

const char* rgbModeName(int mode) {
    switch (mode) {
        case 0: return "Off";
        case 1: return "Static";
        case 2: return "2-Color Wave";
        case 3: return "2-Color Moving";
        case 4: return "Rainbow";
        case 5: return "Pass-through";
        default: return "Unknown";
    }
}

const char* screenName(int idx) {
    switch (idx) {
        case 0: return "Overview";
        case 1: return "Temperatures";
        case 2: return "Fans";
        case 3: return "RGB";
        case 4: return "Big Temp";
        default: return "Overview";
    }
}

const char* passthroughName(int idx) {
    switch (idx) {
        case 0: return "FAN_PUMP";
        case 1: return "FAN_1";
        case 2: return "FAN_2";
        case 3: return "FAN_3";
        default: return "None";
    }
}

ImVec4 uint32ToImVec4(uint32_t c) {
    return ImVec4(
        static_cast<float>((c >> 16) & 0xFF) / 255.0f,
        static_cast<float>((c >> 8) & 0xFF) / 255.0f,
        static_cast<float>(c & 0xFF) / 255.0f,
        1.0f);
}

bool beginCard(const char* id, float width, float height, ImU32 accentCol) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.13f, 0.15f, 0.18f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    bool open = ImGui::BeginChild(id, ImVec2(width, height), true, ImGuiWindowFlags_NoScrollbar);
    if (accentCol != 0) {
        ImVec2 p0 = ImGui::GetWindowPos();
        ImVec2 p1(p0.x + 3.0f, p0.y + ImGui::GetWindowHeight());
        ImGui::GetWindowDrawList()->AddRectFilled(p0, p1, accentCol, 3.0f);
    }
    return open;
}

void endCard() {
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void drawStatusDot(ImU32 color) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float r = 4.5f;
    ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(pos.x + r, pos.y + 7.5f), r, color);
    ImGui::Dummy(ImVec2(r * 2.0f + 4.0f, 14.0f));
    ImGui::SameLine();
}

} // namespace

void renderHomeTab(AppState& state) {
    std::vector<SensorDisplay> rows;
    {
        std::lock_guard<std::mutex> lock(state.dataMutex);
        rows = state.sensorData;
    }

    Settings settings;
    {
        std::lock_guard<std::mutex> lock(state.settingsMutex);
        settings = state.currentSettings;
    }

    std::map<std::string, LedSettings> rgb;
    {
        std::lock_guard<std::mutex> lock(state.rgbMutex);
        rgb = state.rgbSettings;
    }

    std::map<std::string, FanConfig> fans;
    {
        std::lock_guard<std::mutex> lock(state.fanMutex);
        fans = state.fanConfigs;
    }

    bool connected = false;
    {
        std::lock_guard<std::mutex> lock(state.overlayMutex);
        connected = state.connected;
    }

    ImGui::BeginChild("HomeScroll", ImVec2(0, 0), false);

    const float availW = ImGui::GetContentRegionAvail().x;
    const float gap = 10.0f;

    // --- Section 1: Device Status Cards (3 columns) ---
    ImGui::TextColored(ImVec4(0.65f, 0.72f, 0.80f, 1.0f), "DEVICE OVERVIEW");
    ImGui::Spacing();

    const float statusCardW = (availW - gap * 2.0f) / 3.0f;
    const float statusCardH = 100.0f;

    // Card 1: Connection & Network Mode
    if (beginCard("CardConn", statusCardW, statusCardH,
                  connected ? IM_COL32(34, 197, 94, 255) : IM_COL32(239, 68, 68, 255))) {
        ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "CONNECTION & NETWORK");
        ImGui::Spacing();
        drawStatusDot(connected ? IM_COL32(34, 197, 94, 255) : IM_COL32(239, 68, 68, 255));
        ImGui::TextUnformatted(connected ? "USB CDC Connected" : "Disconnected");

        if (settings.offlineMode) {
            ImGui::TextColored(ImVec4(0.98f, 0.75f, 0.14f, 1.0f), "Mode: Offline (AP Only)");
        } else if (!settings.ssid.empty()) {
            ImGui::Text("WiFi: %s", settings.ssid.c_str());
        } else {
            ImGui::TextDisabled("WiFi: Not configured");
        }
        ImGui::TextDisabled("MQTT: %s", settings.mqttEnable ? "Enabled" : "Off");
    }
    endCard();
    ImGui::SameLine(0.0f, gap);

    // Card 2: RGB Status
    bool anyRgbOn = (rgb["LED_0"].mode != 0) || (rgb["LED_1"].mode != 0);
    if (beginCard("CardRgb", statusCardW, statusCardH,
                  anyRgbOn ? IM_COL32(168, 85, 247, 255) : IM_COL32(100, 116, 139, 258))) {
        ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "RGB LIGHTING");
        ImGui::Spacing();
        for (int i = 0; i < 2; ++i) {
            const std::string key = (i == 0) ? "LED_0" : "LED_1";
            const auto& led = rgb[key];
            ImGui::Text("ARGB #%d: %s", i + 1, rgbModeName(led.mode));
            if (led.mode != 0 && led.mode != 4) {
                ImGui::SameLine();
                ImGui::ColorButton(("##c1_" + key).c_str(), uint32ToImVec4(led.startColor),
                                   ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker, ImVec2(12, 12));
                if (led.mode == 2 || led.mode == 3) {
                    ImGui::SameLine();
                    ImGui::ColorButton(("##c2_" + key).c_str(), uint32ToImVec4(led.endColor),
                                       ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker, ImVec2(12, 12));
                }
            }
        }
    }
    endCard();
    ImGui::SameLine(0.0f, gap);

    // Card 3: Display & System
    if (beginCard("CardSys", statusCardW, statusCardH, IM_COL32(59, 130, 246, 258))) {
        ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "DEVICE & DISPLAY");
        ImGui::Spacing();
        ImGui::Text("Screen: %s", screenName(settings.currentScreen));
        ImGui::Text("Passthrough: %s", passthroughName(settings.fanPassthrough));
        ImGui::TextDisabled("Host: %s", settings.hostname.empty() ? "waku-ctl.local" : settings.hostname.c_str());
    }
    endCard();

    ImGui::Spacing();
    ImGui::Spacing();

    // --- Section 2: Temperatures ---
    ImGui::TextColored(ImVec4(0.65f, 0.72f, 0.80f, 1.0f), "TEMPERATURES");
    ImGui::Spacing();

    const float tempCardW = (availW - gap * 2.0f) / 3.0f;
    for (int i = 0; i < 3; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, gap);
        const auto& r = rows[i];
        char cid[16];
        std::snprintf(cid, sizeof(cid), "TempCard%d", i);
        if (beginCard(cid, tempCardW, 76.0f, IM_COL32(249, 115, 22, 255))) {
            ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "Sensor %d", i);
            ImGui::Spacing();
            ImGui::SetWindowFontScale(1.45f);
            ImGui::Text("%s %s", r.value.c_str(), r.unit.c_str());
            ImGui::SetWindowFontScale(1.0f);
        }
        endCard();
    }

    ImGui::Spacing();

    // Delta temps (rows 3, 4, 5)
    const char* deltaLabels[3] = {"Delta T1 - T2", "Delta T1 - T3", "Delta T2 - T3"};
    for (int i = 0; i < 3; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, gap);
        const auto& r = rows[3 + i];
        char cid[16];
        std::snprintf(cid, sizeof(cid), "DeltaCard%d", i);
        if (beginCard(cid, tempCardW, 56.0f, IM_COL32(234, 179, 8, 255))) {
            ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "%s", deltaLabels[i]);
            ImGui::Text("%s %s", r.value.c_str(), r.unit.c_str());
        }
        endCard();
    }

    ImGui::Spacing();
    ImGui::Spacing();

    // --- Section 3: Fans & Pump ---
    ImGui::TextColored(ImVec4(0.65f, 0.72f, 0.80f, 1.0f), "FANS & PUMP");
    ImGui::Spacing();

    const float fanCardW = (availW - gap * 3.0f) / 4.0f;
    const char* fanTitles[4] = {"Pump (FAN 0)", "Fan 1", "Fan 2", "Fan 3"};
    const char* fanKeys[4] = {"FAN_0", "FAN_1", "FAN_2", "FAN_3"};
    for (int i = 0; i < 4; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, gap);
        const auto& r = rows[6 + i];
        const auto& fcfg = fans[fanKeys[i]];
        char cid[16];
        std::snprintf(cid, sizeof(cid), "FanCard%d", i);
        if (beginCard(cid, fanCardW, 84.0f, IM_COL32(56, 189, 248, 255))) {
            ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "%s", fanTitles[i]);
            ImGui::SetWindowFontScale(1.35f);
            ImGui::Text("%s %s", r.value.c_str(), r.unit.c_str());
            ImGui::SetWindowFontScale(1.0f);
            ImGui::TextDisabled("Mode: %s", (fcfg.mode == 1) ? "PID" : "Curve");
        }
        endCard();
    }

    ImGui::EndChild();
}

} // namespace waku
