#include "ui_tabs.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <imgui.h>
#include <map>
#include <string>
#include <vector>

namespace waku {

namespace {

constexpr const char* kFanIds[4] = {"FAN_0", "FAN_1", "FAN_2", "FAN_3"};
constexpr const char* kFanTitles[4] = {
    "Fan Pump / Header #0",
    "Fan Header #1",
    "Fan Header #2",
    "Fan Header #3"
};

struct CurvesEditState {
    bool initialized = false;
    uint64_t syncedVersion = 0;
    std::map<std::string, FanConfig> configs;
    std::array<int, 4> copyFromIdx{0, 0, 0, 0};
};

int tempThToAlarmIdx(int tempTh) {
    if (tempTh >= 999) return 0;
    switch (tempTh) {
        case 30: return 1;
        case 40: return 2;
        case 50: return 3;
        case 60: return 4;
        case 70: return 5;
        case 80: return 6;
        case 90: return 7;
        default: return 0;
    }
}

int alarmIdxToTempTh(int idx) {
    constexpr int vals[] = {999, 30, 40, 50, 60, 70, 80, 90};
    return (idx >= 0 && idx < 8) ? vals[idx] : 999;
}

int dutyThToAlarmIdx(int dutyTh) {
    if (dutyTh < 0) return 0;
    switch (dutyTh) {
        case 100: return 1;
        case 200: return 2;
        case 300: return 3;
        case 500: return 4;
        default:  return 0;
    }
}

int alarmIdxToDutyTh(int idx) {
    constexpr int vals[] = {-1, 100, 200, 300, 500};
    return (idx >= 0 && idx < 5) ? vals[idx] : -1;
}

void drawCurvePreview(const std::vector<FanCurvePoint>& pts, const std::string& unit) {
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float totalW = std::clamp(avail.x, 360.0f, 640.0f);
    float totalH = 200.0f;
    constexpr float padLeft = 42.0f;
    constexpr float padRight = 18.0f;
    constexpr float padTop = 12.0f;
    constexpr float padBottom = 26.0f;

    ImVec2 outerP0 = ImGui::GetCursorScreenPos();
    ImVec2 outerP1(outerP0.x + totalW, outerP0.y + totalH);
    ImVec2 plotP0(outerP0.x + padLeft, outerP0.y + padTop);
    ImVec2 plotP1(outerP1.x - padRight, outerP1.y - padBottom);
    float plotW = plotP1.x - plotP0.x;
    float plotH = plotP1.y - plotP0.y;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(outerP0, outerP1, IM_COL32(22, 25, 31, 255), 4.0f);
    dl->AddRect(outerP0, outerP1, IM_COL32(65, 70, 80, 255), 4.0f);

    // Y-axis grid & labels every 20% (0% .. 100%)
    for (int pct = 0; pct <= 100; pct += 20) {
        float frac = static_cast<float>(pct) / 100.0f;
        float y = plotP1.y - frac * plotH;
        dl->AddLine(ImVec2(plotP0.x, y), ImVec2(plotP1.x, y), IM_COL32(50, 55, 65, 190));
        char yLbl[16];
        std::snprintf(yLbl, sizeof(yLbl), "%d%%", pct);
        ImVec2 ts = ImGui::CalcTextSize(yLbl);
        dl->AddText(ImVec2(plotP0.x - ts.x - 6.0f, y - ts.y * 0.5f), IM_COL32(160, 170, 185, 255), yLbl);
    }

    // X-axis grid & labels every 20 C (0 .. 100 C, converted to F if unit == "F")
    for (int tc = 0; tc <= 100; tc += 20) {
        float frac = static_cast<float>(tc) / 100.0f;
        float x = plotP0.x + frac * plotW;
        dl->AddLine(ImVec2(x, plotP0.y), ImVec2(x, plotP1.y), IM_COL32(50, 55, 65, 190));
        int dispT = (unit == "F") ? ((tc * 9 / 5) + 32) : tc;
        char xLbl[16];
        std::snprintf(xLbl, sizeof(xLbl), "%d°%s", dispT, unit.c_str());
        ImVec2 ts = ImGui::CalcTextSize(xLbl);
        dl->AddText(ImVec2(x - ts.x * 0.5f, plotP1.y + 5.0f), IM_COL32(160, 170, 185, 255), xLbl);
    }

    dl->AddRect(plotP0, plotP1, IM_COL32(85, 92, 105, 255));

    if (pts.size() >= 2) {
        std::vector<ImVec2> screenPts;
        screenPts.reserve(pts.size());
        for (const auto& pt : pts) {
            float tx = std::clamp(static_cast<float>(pt.temp) / 100.0f, 0.0f, 1.0f);
            float fy = std::clamp(static_cast<float>(pt.fan) / 255.0f, 0.0f, 1.0f);
            screenPts.emplace_back(plotP0.x + tx * plotW, plotP1.y - fy * plotH);
        }
        dl->AddPolyline(screenPts.data(), static_cast<int>(screenPts.size()),
                        IM_COL32(80, 180, 255, 255), ImDrawFlags_None, 2.2f);
        for (const auto& sp : screenPts) {
            dl->AddCircleFilled(sp, 4.5f, IM_COL32(255, 200, 80, 255));
        }
    }

    ImGui::Dummy(ImVec2(totalW, totalH));
}

void drawPidPreview(double kp, double ki, double kd, double dispTarget, const std::string& unit) {
    const double targetSp = (dispTarget > 0.0) ? dispTarget : 30.0;
    const PidSimResult sim = simulatePidResponse(kp, ki, kd, targetSp);

    ImGui::TextUnformatted("Output");
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float w = std::max(avail.x, 300.0f);
    float h = 190.0f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 p1(p0.x + w, p0.y + h);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, IM_COL32(22, 25, 31, 255), 4.0f);
    dl->AddRect(p0, p1, IM_COL32(65, 70, 80, 255), 4.0f);

    // Horizontal grid lines
    for (int g = 1; g <= 5; ++g) {
        float y = p0.y + (h / 6.0f) * static_cast<float>(g);
        dl->AddLine(ImVec2(p0.x, y), ImVec2(p1.x, y), IM_COL32(45, 50, 58, 200));
    }

    const float maxGraphVal = std::max(static_cast<float>(targetSp) * 1.35f, 10.0f);
    const std::size_t n = sim.setpoints.size();
    if (n >= 2) {
        const float stepX = w / static_cast<float>(n - 1);
        const float scaleY = h / maxGraphVal;

        // Setpoint (dashed blue)
        for (std::size_t s = 0; s + 1 < n; s += 2) {
            float x0 = p0.x + static_cast<float>(s) * stepX;
            float y0 = p1.y - std::clamp(sim.setpoints[s] * scaleY, 0.0f, h);
            float x1 = p0.x + static_cast<float>(s + 1) * stepX;
            float y1 = p1.y - std::clamp(sim.setpoints[s + 1] * scaleY, 0.0f, h);
            dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(59, 130, 246, 255), 2.0f);
        }

        // Process value (solid green)
        std::vector<ImVec2> pts;
        pts.reserve(n);
        for (std::size_t s = 0; s < n; ++s) {
            float x = p0.x + static_cast<float>(s) * stepX;
            float y = p1.y - std::clamp(sim.values[s] * scaleY, 0.0f, h);
            pts.emplace_back(x, y);
        }
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()),
                        IM_COL32(34, 197, 94, 255), ImDrawFlags_None, 2.2f);
    }

    // Legend & time caption
    char spLegend[48];
    std::snprintf(spLegend, sizeof(spLegend), "-- Setpoint (%.0f°%s)", targetSp, unit.c_str());
    dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 8.0f), IM_COL32(96, 165, 250, 255), spLegend);
    dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 24.0f), IM_COL32(74, 222, 128, 255), "— Current value");
    dl->AddText(ImVec2(p0.x + 10.0f, p1.y - 18.0f), IM_COL32(148, 163, 184, 220), "Total time: 20s");

    ImGui::Dummy(ImVec2(w, h));
    ImGui::Spacing();

    // 4 KPI Cards
    if (ImGui::BeginTable("PidKpis", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "SETPOINT");
        ImGui::TextColored(ImVec4(0.38f, 0.65f, 0.98f, 1.0f), "%.1f °%s", targetSp, unit.c_str());

        ImGui::TableSetColumnIndex(1);
        ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "CURRENT VALUE");
        ImGui::TextColored(ImVec4(0.29f, 0.87f, 0.50f, 1.0f), "%.1f °%s", sim.finalValue, unit.c_str());

        ImGui::TableSetColumnIndex(2);
        ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "ERROR");
        ImGui::TextColored(ImVec4(0.97f, 0.44f, 0.44f, 1.0f), "%.1f °%s", sim.error, unit.c_str());

        ImGui::TableSetColumnIndex(3);
        ImGui::TextColored(ImVec4(0.58f, 0.64f, 0.72f, 1.0f), "RESPONSE TIME");
        if (sim.settled) {
            ImGui::TextColored(ImVec4(0.98f, 0.75f, 0.14f, 1.0f), "%.2f s", sim.responseTimeSec);
        } else {
            ImGui::TextColored(ImVec4(0.98f, 0.75f, 0.14f, 1.0f), "-");
        }

        ImGui::EndTable();
    }
}

} // namespace

void renderCurvesTab(AppState& state) {
    static CurvesEditState edit;

    std::vector<std::string> sensors;
    {
        std::lock_guard<std::mutex> lock(state.sensorsMutex);
        sensors = state.availableSensors;
    }
    if (sensors.empty()) {
        sensors = {"Sensor 0", "Sensor 1", "Sensor 2"};
    }

    std::string unit = "C";
    {
        std::lock_guard<std::mutex> lock(state.settingsMutex);
        if (!state.currentSettings.units.empty()) {
            unit = state.currentSettings.units;
        }
    }

    {
        std::lock_guard<std::mutex> lock(state.fanMutex);
        if (!edit.initialized || edit.syncedVersion != state.fanVersion) {
            edit.configs = state.fanConfigs;
            edit.syncedVersion = state.fanVersion;
            edit.initialized = true;
        }
    }

    ImGui::BeginChild("CurvesScroll", ImVec2(0, -40.0f), false);

    for (int f = 0; f < 4; ++f) {
        const std::string id = kFanIds[f];
        FanConfig& cfg = edit.configs[id];
        while (cfg.curves.size() < 5) {
            cfg.curves.push_back({30.0 + static_cast<double>(cfg.curves.size()) * 10.0, 50});
        }

        ImGui::PushID(id.c_str());
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.22f, 0.25f, 0.30f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.28f, 0.32f, 0.38f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.32f, 0.36f, 0.43f, 1.0f));
        bool open = ImGui::CollapsingHeader(kFanTitles[f], ImGuiTreeNodeFlags_DefaultOpen);
        ImGui::PopStyleColor(3);
        if (open) {
            // Copy from row
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Copy from:");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(110.0f);
            ImGui::Combo("##copyFrom", &edit.copyFromIdx[f], kFanIds, 4);
            ImGui::SameLine();
            if (ImGui::Button("Copy")) {
                int srcIdx = edit.copyFromIdx[f];
                if (srcIdx != f) {
                    cfg = edit.configs[kFanIds[srcIdx]];
                }
            }

            ImGui::Spacing();

            // Temp Source
            std::vector<const char*> sensorPtrs;
            sensorPtrs.reserve(sensors.size());
            for (const auto& s : sensors) sensorPtrs.push_back(s.c_str());
            if (cfg.sensor < 0 || cfg.sensor >= static_cast<int>(sensorPtrs.size())) cfg.sensor = 0;
            ImGui::Combo("Temp Source", &cfg.sensor, sensorPtrs.data(), static_cast<int>(sensorPtrs.size()));

            // Temp Alarm
            std::array<std::string, 8> tempAlarmStrs = {
                "No alarm",
                ">= 30°" + unit, ">= 40°" + unit, ">= 50°" + unit,
                ">= 60°" + unit, ">= 70°" + unit, ">= 80°" + unit, ">= 90°" + unit
            };
            const char* tempAlarmItems[8];
            for (int i = 0; i < 8; ++i) tempAlarmItems[i] = tempAlarmStrs[i].c_str();
            int taIdx = tempThToAlarmIdx(cfg.tempTh);
            if (ImGui::Combo("Temp Alarm", &taIdx, tempAlarmItems, 8)) {
                cfg.tempTh = alarmIdxToTempTh(taIdx);
            }

            // Fan Alarm
            const char* fanAlarmItems[] = {"No alarm", "< 100 RPM", "< 200 RPM", "< 300 RPM", "< 500 RPM"};
            int faIdx = dutyThToAlarmIdx(cfg.dutyTh);
            if (ImGui::Combo("Fan Alarm", &faIdx, fanAlarmItems, 5)) {
                cfg.dutyTh = alarmIdxToDutyTh(faIdx);
            }

            // Halt On
            const char* haltItems[] = {"No halt", "Halt on fan speed alarm", "Halt on temperature alarm", "Halt on both"};
            ImGui::Combo("Halt On", &cfg.haltOn, haltItems, 4);

            // Step Duration
            if (cfg.sudDur < 1) cfg.sudDur = 1;
            if (cfg.sudDur > 100) cfg.sudDur = 100;
            ImGui::SliderInt("Step Duration (sec)", &cfg.sudDur, 1, 100);

            // Mode
            const char* modeItems[] = {"Curve", "PID"};
            ImGui::Combo("Mode", &cfg.mode, modeItems, 2);

            ImGui::Spacing();
            if (cfg.mode == 0) {
                drawCurvePreview(cfg.curves, unit);
                ImGui::Spacing();
                for (int p = 0; p < 5; ++p) {
                    ImGui::PushID(p);
                    float tVal = static_cast<float>(cfg.curves[p].temp);
                    int fanVal = cfg.curves[p].fan;

                    double minT = (p > 0) ? cfg.curves[p - 1].temp : 0.0;
                    double maxT = (p < 4) ? cfg.curves[p + 1].temp : 100.0;
                    int minF = (p > 0) ? cfg.curves[p - 1].fan : 0;
                    int maxF = (p < 4) ? cfg.curves[p + 1].fan : 255;

                    char tFmt[32];
                    int dispT = (unit == "F") ? static_cast<int>((tVal * 9.0f / 5.0f) + 32.0f) : static_cast<int>(tVal);
                    std::snprintf(tFmt, sizeof(tFmt), "P%d Temp: %d°%s", p + 1, dispT, unit.c_str());

                    ImGui::SetNextItemWidth(220.0f);
                    if (ImGui::SliderFloat("##temp", &tVal, 0.0f, 100.0f, tFmt)) {
                        double clamped = std::clamp(static_cast<double>(static_cast<int>(tVal)), minT, maxT);
                        cfg.curves[p].temp = clamped;
                    }
                    ImGui::SameLine();

                    char fFmt[32];
                    std::snprintf(fFmt, sizeof(fFmt), "P%d Fan: %d%%%%", p + 1, static_cast<int>(fanVal / 2.55f));
                    ImGui::SetNextItemWidth(220.0f);
                    if (ImGui::SliderInt("##fan", &fanVal, 0, 255, fFmt)) {
                        cfg.curves[p].fan = std::clamp(fanVal, minF, maxF);
                    }
                    ImGui::PopID();
                }
            } else {
                const char* presets[] = {"Custom", "Conservative", "Balanced", "Aggressive", "P only"};
                std::string curPreset = detectPidPreset(cfg.pidKp, cfg.pidKi, cfg.pidKd);
                int presetIdx = 0;
                for (int i = 0; i < 5; ++i) {
                    if (curPreset == presets[i]) { presetIdx = i; break; }
                }
                if (ImGui::Combo("PID Preset", &presetIdx, presets, 5)) {
                    switch (presetIdx) {
                        case 1: cfg.pidKp = 1.20; cfg.pidKi = 1.20; cfg.pidKd = 0.08; break;
                        case 2: cfg.pidKp = 1.60; cfg.pidKi = 1.80; cfg.pidKd = 0.10; break;
                        case 3: cfg.pidKp = 2.00; cfg.pidKi = 2.00; cfg.pidKd = 0.20; break;
                        case 4: cfg.pidKp = 1.20; cfg.pidKi = 0.00; cfg.pidKd = 0.00; break;
                        default: break;
                    }
                }

                auto pidParamRow = [](const char* label, double& val, float sliderMax, double inputMax) {
                    ImGui::PushID(label);
                    float fVal = static_cast<float>(val);
                    ImGui::SetNextItemWidth(260.0f);
                    if (ImGui::SliderFloat(label, &fVal, 0.0f, sliderMax, "%.2f")) {
                        val = fVal;
                    }
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(90.0f);
                    double dVal = val;
                    if (ImGui::InputDouble("##input", &dVal, 0.0, 0.0, "%.2f")) {
                        val = std::clamp(dVal, 0.0, inputMax);
                    }
                    ImGui::PopID();
                };

                pidParamRow("Kp", cfg.pidKp, 5.0f, 10.0);
                pidParamRow("Ki", cfg.pidKi, 5.0f, 10.0);
                pidParamRow("Kd", cfg.pidKd, 1.0f, 5.0);

                double dispTarget = (unit == "F") ? (cfg.pidSetpoint * 9.0 / 5.0 + 32.0) : cfg.pidSetpoint;
                if (ImGui::InputDouble(("Target Temp (°" + unit + ")").c_str(), &dispTarget, 1.0, 5.0, "%.1f")) {
                    cfg.pidSetpoint = (unit == "F") ? ((dispTarget - 32.0) * 5.0 / 9.0) : dispTarget;
                }

                int minPct = static_cast<int>(cfg.minDuty / 2.55 + 0.5);
                int maxPct = static_cast<int>(cfg.maxDuty / 2.55 + 0.5);
                if (ImGui::SliderInt("Min Duty (%)", &minPct, 0, 100)) cfg.minDuty = static_cast<int>(minPct * 2.55);
                if (ImGui::SliderInt("Max Duty (%)", &maxPct, 0, 100)) cfg.maxDuty = static_cast<int>(maxPct * 2.55);

                ImGui::Spacing();
                drawPidPreview(cfg.pidKp, cfg.pidKi, cfg.pidKd, dispTarget, unit);
                ImGui::Spacing();
                ImGui::TextDisabled("Kp: Reaction Speed | Ki: Correction Strength | Kd: Stability");
            }
            ImGui::Spacing();
        }
        ImGui::PopID();
    }

    ImGui::EndChild();

    ImGui::Separator();
    if (ImGui::Button("Save Curves")) {
        nlohmann::json payload = edit.configs;
        state.enqueueCommand("save-curves " + payload.dump());
    }
}

} // namespace waku
