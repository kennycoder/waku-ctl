#include "ui_tabs.hpp"
#include <imgui.h>
#include <map>
#include <string>

namespace waku {

namespace {

struct RgbEditState {
    bool initialized = false;
    uint64_t syncedVersion = 0;
    std::map<std::string, LedSettings> leds;
};

void uint32ToRgbFloat(uint32_t c, float out[3]) {
    out[0] = static_cast<float>((c >> 16) & 0xFF) / 255.0f;
    out[1] = static_cast<float>((c >> 8) & 0xFF) / 255.0f;
    out[2] = static_cast<float>(c & 0xFF) / 255.0f;
}

uint32_t rgbFloatToUint32(const float in[3]) {
    auto clamp8 = [](float v) -> uint32_t {
        int iv = static_cast<int>(v * 255.0f + 0.5f);
        if (iv < 0) iv = 0;
        if (iv > 255) iv = 255;
        return static_cast<uint32_t>(iv);
    };
    return (clamp8(in[0]) << 16) | (clamp8(in[1]) << 8) | clamp8(in[2]);
}

void renderLedSection(const char* id, const char* title, LedSettings& led) {
    ImGui::PushID(id);
    ImGui::TextUnformatted(title);
    ImGui::Separator();

    const char* modes[] = {
        "Off",
        "Static single color",
        "2 color wave effect",
        "2 color moving effect",
        "Rainbow effect",
        "Pass-through"
    };
    if (led.mode < 0 || led.mode > 5) led.mode = 0;
    ImGui::Combo("Mode", &led.mode, modes, 6);

    if (led.numLeds < 1) led.numLeds = 1;
    if (led.numLeds > 96) led.numLeds = 96;
    ImGui::SliderInt("Num LEDs", &led.numLeds, 1, 96);

    float c1[3];
    uint32ToRgbFloat(led.startColor, c1);
    if (ImGui::ColorEdit3("Color 1", c1)) {
        led.startColor = rgbFloatToUint32(c1);
    }

    float c2[3];
    uint32ToRgbFloat(led.endColor, c2);
    if (ImGui::ColorEdit3("Color 2", c2)) {
        led.endColor = rgbFloatToUint32(c2);
    }

    if (led.speed < 1) led.speed = 1;
    if (led.speed > 100) led.speed = 100;
    ImGui::SliderInt("Speed", &led.speed, 1, 100);

    ImGui::PopID();
    ImGui::Spacing();
}

} // namespace

void renderRgbTab(AppState& state) {
    static RgbEditState edit;

    {
        std::lock_guard<std::mutex> lock(state.rgbMutex);
        if (!edit.initialized || edit.syncedVersion != state.rgbVersion) {
            edit.leds = state.rgbSettings;
            edit.syncedVersion = state.rgbVersion;
            edit.initialized = true;
        }
    }

    ImGui::BeginChild("RgbScroll", ImVec2(0, -40.0f), false);

    renderLedSection("LED_0", "ARGB Header #1", edit.leds["LED_0"]);

    if (ImGui::Button("Copy to Header #2")) {
        edit.leds["LED_1"] = edit.leds["LED_0"];
    }
    ImGui::SameLine();
    if (ImGui::Button("Copy to Header #1")) {
        edit.leds["LED_0"] = edit.leds["LED_1"];
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    renderLedSection("LED_1", "ARGB Header #2", edit.leds["LED_1"]);

    ImGui::EndChild();

    ImGui::Separator();
    if (ImGui::Button("Save Colors")) {
        nlohmann::json payload = edit.leds;
        state.enqueueCommand("save-rgb " + payload.dump());
    }
}

} // namespace waku
