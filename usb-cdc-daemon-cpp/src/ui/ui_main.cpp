#include "ui_tabs.hpp"
#include "../platform/tray.hpp"
#include "../tray_icon_data.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

namespace waku {

namespace {

enum class NavTab {
    Home = 0,
    Curves = 1,
    Rgb = 2,
    Settings = 3
};

struct SetupWizardState {
    int selectedSsidIdx = 0;
    char password[128]{};
    char hostname[128] = "waku-ctl.local";
    int unitsIdx = 0;
};

void applyDarkTheme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 4.0f;
    style.PopupRounding = 4.0f;
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.FramePadding = ImVec2(8.0f, 5.0f);
}

void renderConnectionOverlay(const std::string& message, ImVec2 winSize) {
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(winSize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.78f));
    constexpr ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##ConnectionOverlay", nullptr, flags)) {
        ImVec2 textSize = ImGui::CalcTextSize(message.c_str());
        ImGui::SetCursorPos(ImVec2((winSize.x - textSize.x) * 0.5f, (winSize.y - textSize.y) * 0.5f));
        ImGui::TextUnformatted(message.c_str());
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

void renderSetupOverlay(AppState& state, SetupWizardState& wiz, ImVec2 winSize) {
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(winSize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.85f));
    constexpr ImGuiWindowFlags bgFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##SetupOverlayBg", nullptr, bgFlags)) {
        ImVec2 cardSize(460.0f, 320.0f);
        ImGui::SetCursorPos(ImVec2((winSize.x - cardSize.x) * 0.5f, (winSize.y - cardSize.y) * 0.5f));
        if (ImGui::BeginChild("SetupCard", cardSize, true)) {
            ImGui::TextUnformatted("WiFi Setup - Configure your WaKu Controller");
            ImGui::Separator();
            ImGui::Spacing();

            bool scanning = false;
            bool timedOut = false;
            std::vector<std::string> options = {"-- Offline (AP) Mode --"};
            {
                std::lock_guard<std::mutex> lock(state.networksMutex);
                scanning = state.waitingForNetworks;
                timedOut = state.networksScanTimedOut;
                for (const auto& n : state.networks) {
                    options.push_back(n);
                }
            }

            if (wiz.selectedSsidIdx >= static_cast<int>(options.size())) {
                wiz.selectedSsidIdx = 0;
            }
            std::vector<const char*> optPtrs;
            optPtrs.reserve(options.size());
            for (const auto& o : options) optPtrs.push_back(o.c_str());

            ImGui::SetNextItemWidth(260.0f);
            if (scanning) {
                ImGui::BeginDisabled();
                const char* scanLabel = "Scanning...";
                int dummy = 0;
                ImGui::Combo("WiFi Network", &dummy, &scanLabel, 1);
                ImGui::EndDisabled();
            } else {
                ImGui::Combo("WiFi Network", &wiz.selectedSsidIdx, optPtrs.data(), static_cast<int>(optPtrs.size()));
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(scanning);
            if (ImGui::Button("Refresh")) {
                state.enqueueCommand("networks");
            }
            ImGui::EndDisabled();

            if (timedOut) {
                ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Scan timed out (click Refresh)");
            }

            ImGui::InputText("WiFi Password", wiz.password, sizeof(wiz.password), ImGuiInputTextFlags_Password);
            ImGui::InputText("Hostname", wiz.hostname, sizeof(wiz.hostname));
            const char* units[] = {"C", "F"};
            ImGui::Combo("Units", &wiz.unitsIdx, units, 2);

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::Button("Finish Setup & Connect", ImVec2(-1.0f, 34.0f))) {
                state.setWaitingForNetworks(false);
                Settings s;
                if (wiz.selectedSsidIdx == 0) {
                    s.ssid = "";
                    s.offlineMode = true;
                } else {
                    s.ssid = options[wiz.selectedSsidIdx];
                    s.offlineMode = false;
                }
                s.password = wiz.password;
                s.hostname = wiz.hostname;
                s.units = (wiz.unitsIdx == 1) ? "F" : "C";
                s.telItv = 30000;
                s.setupDone = true;

                {
                    std::lock_guard<std::mutex> lock(state.settingsMutex);
                    state.currentSettings = s;
                    ++state.settingsVersion;
                }
                {
                    std::lock_guard<std::mutex> lock(state.overlayMutex);
                    state.setupOverlayVisible = false;
                }

                nlohmann::json payload = s;
                state.enqueueCommand("save-settings " + payload.dump());
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

} // namespace

int runMainGui(AppState& state) {
    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialize GLFW\n");
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    glfwWindowHint(GLFW_SCALE_FRAMEBUFFER, GLFW_TRUE);
    glfwWindowHintString(GLFW_WAYLAND_APP_ID, "com.kennyslabs.wakuctl");
    glfwWindowHintString(GLFW_X11_CLASS_NAME, "com.kennyslabs.wakuctl");

#ifndef _WIN32
    // Ensure Wayland/desktop shell can resolve our icon via app_id
    {
        namespace fs = std::filesystem;
        const char* home = std::getenv("HOME");
        if (home && *home) {
            std::error_code ec;
            fs::path iconDir = fs::path(home) / ".local/share/icons/hicolor/256x256/apps";
            fs::path appDir  = fs::path(home) / ".local/share/applications";
            fs::create_directories(iconDir, ec);
            fs::create_directories(appDir, ec);

            fs::path iconPath = iconDir / "com.kennyslabs.wakuctl.png";
            if (!fs::exists(iconPath, ec)) {
                std::ofstream ofs(iconPath, std::ios::binary | std::ios::trunc);
                ofs.write(reinterpret_cast<const char*>(kTrayPngData), static_cast<std::streamsize>(kTrayPngSize));
            }

            fs::path systemDesktop = "/usr/share/applications/com.kennyslabs.wakuctl.desktop";
            fs::path desktopPath = appDir / "com.kennyslabs.wakuctl.desktop";
            if (!fs::exists(systemDesktop, ec) && !fs::exists(desktopPath, ec)) {
                fs::path exePath = fs::read_symlink("/proc/self/exe", ec);
                std::string execLine = (!ec && !exePath.empty()) ? ("\"" + exePath.string() + "\"") : "waku-ctl-manager";
                std::ofstream ofs(desktopPath, std::ios::trunc);
                ofs << "[Desktop Entry]\n"
                    << "Type=Application\n"
                    << "Name=Waku Controller\n"
                    << "Exec=" << execLine << "\n"
                    << "Icon=com.kennyslabs.wakuctl\n"
                    << "Terminal=false\n"
                    << "Categories=Utility;System;\n";
            }
        }
    }
#endif

    auto tray = createSystemTray();
    bool trayActive = tray->init(
        [&state]() { state.showWindowRequested.store(true); },
        [&state]() { state.quitRequested.store(true); });

    bool startHidden = state.startMinimized.load() && trayActive;
    if (startHidden) {
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    }

    GLFWwindow* window = glfwCreateWindow(900, 600, "Waku Controller", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }

    // Set window icon from embedded tray.png
    {
        int w = 0, h = 0, ch = 0;
        unsigned char* pixels = stbi_load_from_memory(kTrayPngData, static_cast<int>(kTrayPngSize), &w, &h, &ch, 4);
        if (pixels) {
            GLFWimage img{w, h, pixels};
            glfwSetWindowIcon(window, 1, &img);
            stbi_image_free(pixels);
        }
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    applyDarkTheme();

    // Load crisp TrueType font scaled for HiDPI (e.g. Wayland 150% scaling)
    {
        float xscale = 1.0f, yscale = 1.0f;
        glfwGetWindowContentScale(window, &xscale, &yscale);
        float dpiScale = (xscale > 1.0f) ? xscale : 1.0f;

        ImGuiIO& io = ImGui::GetIO();
        ImFontConfig fontCfg;
        fontCfg.OversampleH = 2;
        fontCfg.OversampleV = 2;

        const char* fontCandidates[] = {
#ifdef _WIN32
            "C:\\Windows\\Fonts\\segoeui.ttf",
            "C:\\Windows\\Fonts\\arial.ttf",
#else
            "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
            "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "/usr/share/fonts/TTF/DejaVuSans.ttf",
#endif
        };

        ImFont* loaded = nullptr;
        for (const char* path : fontCandidates) {
            std::error_code ec;
            if (std::filesystem::exists(path, ec)) {
                loaded = io.Fonts->AddFontFromFileTTF(path, 15.0f * dpiScale, &fontCfg, io.Fonts->GetGlyphRangesDefault());
                if (loaded) break;
            }
        }
        if (!loaded) {
            fontCfg.SizePixels = 13.0f * dpiScale;
            io.Fonts->AddFontDefault(&fontCfg);
        }
        io.FontGlobalScale = 1.0f / dpiScale;
    }

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    NavTab activeTab = NavTab::Home;
    SetupWizardState setupWiz;

    while (!state.quitRequested.load()) {
        tray->pollEvents();

        if (state.showWindowRequested.exchange(false)) {
            glfwShowWindow(window);
            glfwFocusWindow(window);
        }

        if (glfwWindowShouldClose(window)) {
            if (trayActive) {
                glfwSetWindowShouldClose(window, GLFW_FALSE);
                glfwHideWindow(window);
            } else {
                state.quitRequested.store(true);
                break;
            }
        }

        if (!glfwGetWindowAttrib(window, GLFW_VISIBLE)) {
            glfwWaitEventsTimeout(0.1);
            continue;
        }

        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        int winW = 900, winH = 600;
        glfwGetWindowSize(window, &winW, &winH);
        ImVec2 winSize(static_cast<float>(winW), static_cast<float>(winH));

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(winSize);
        constexpr ImGuiWindowFlags rootFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings;

        if (ImGui::Begin("Root", nullptr, rootFlags)) {
            // Left Sidebar
            ImGui::BeginChild("Sidebar", ImVec2(160.0f, 0.0f), true);
            ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(34.0f, 5.0f));

            auto drawNavIcon = [](ImDrawList* dl, ImVec2 center, int iconKind) {
                const ImU32 col = IM_COL32(225, 232, 240, 255);
                switch (iconKind) {
                    case 0: { // Home (house)
                        dl->AddTriangle(
                            ImVec2(center.x, center.y - 6.0f),
                            ImVec2(center.x - 6.5f, center.y),
                            ImVec2(center.x + 6.5f, center.y), col, 1.5f);
                        dl->AddRect(
                            ImVec2(center.x - 4.5f, center.y),
                            ImVec2(center.x + 4.5f, center.y + 6.0f), col, 0.0f, 0, 1.5f);
                        break;
                    }
                    case 1: { // Curves (stepped curve)
                        ImVec2 pts[4] = {
                            {center.x - 6.0f, center.y + 5.0f},
                            {center.x - 1.5f, center.y + 2.0f},
                            {center.x + 2.0f, center.y - 2.5f},
                            {center.x + 6.0f, center.y - 5.5f}
                        };
                        dl->AddPolyline(pts, 4, col, ImDrawFlags_None, 1.8f);
                        for (const auto& p : pts) dl->AddCircleFilled(p, 1.8f, col);
                        break;
                    }
                    case 2: { // RGB (3 colored dots)
                        dl->AddCircleFilled(ImVec2(center.x, center.y - 3.5f), 2.5f, IM_COL32(248, 113, 113, 255));
                        dl->AddCircleFilled(ImVec2(center.x - 3.5f, center.y + 2.5f), 2.5f, IM_COL32(74, 222, 128, 255));
                        dl->AddCircleFilled(ImVec2(center.x + 3.5f, center.y + 2.5f), 2.5f, IM_COL32(96, 165, 250, 255));
                        break;
                    }
                    case 3: { // Settings (gear ring + center)
                        dl->AddCircle(center, 4.5f, col, 12, 1.6f);
                        dl->AddCircleFilled(center, 1.8f, col, 8);
                        break;
                    }
                    case 4: { // Quit (power symbol)
                        dl->PathArcTo(center, 5.2f, -1.0f, 4.14f, 16);
                        dl->PathStroke(IM_COL32(248, 113, 113, 255), ImDrawFlags_None, 1.6f);
                        dl->AddLine(ImVec2(center.x, center.y - 6.5f), ImVec2(center.x, center.y - 1.0f),
                                    IM_COL32(248, 113, 113, 255), 1.6f);
                        break;
                    }
                    default: break;
                }
            };

            auto navButton = [&](const char* label, NavTab tab, int iconKind) {
                bool selected = (activeTab == tab);
                if (selected) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                }
                if (ImGui::Button(label, ImVec2(-1.0f, 34.0f))) {
                    activeTab = tab;
                    if (tab == NavTab::Curves) {
                        state.enqueueCommand("get-sensors");
                        state.enqueueCommand("get-curves");
                    } else if (tab == NavTab::Rgb) {
                        state.enqueueCommand("get-rgb");
                    } else if (tab == NavTab::Settings) {
                        state.enqueueCommand("get-settings");
                    }
                }
                ImVec2 bMin = ImGui::GetItemRectMin();
                ImVec2 bMax = ImGui::GetItemRectMax();
                drawNavIcon(ImGui::GetWindowDrawList(),
                            ImVec2(bMin.x + 16.0f, (bMin.y + bMax.y) * 0.5f), iconKind);
                if (selected) {
                    ImGui::PopStyleColor();
                }
            };

            navButton("Home", NavTab::Home, 0);
            navButton("Curves", NavTab::Curves, 1);
            navButton("RGB", NavTab::Rgb, 2);
            navButton("Settings", NavTab::Settings, 3);

            ImGui::Separator();
            if (ImGui::Button("Quit", ImVec2(-1.0f, 34.0f))) {
                state.quitRequested.store(true);
            }
            {
                ImVec2 bMin = ImGui::GetItemRectMin();
                ImVec2 bMax = ImGui::GetItemRectMax();
                drawNavIcon(ImGui::GetWindowDrawList(),
                            ImVec2(bMin.x + 16.0f, (bMin.y + bMax.y) * 0.5f), 4);
            }
            ImGui::PopStyleVar(2);
            ImGui::EndChild();

            ImGui::SameLine();

            // Main Content Area
            ImGui::BeginChild("Content", ImVec2(0.0f, 0.0f), false);
            switch (activeTab) {
                case NavTab::Home:     renderHomeTab(state); break;
                case NavTab::Curves:   renderCurvesTab(state); break;
                case NavTab::Rgb:      renderRgbTab(state); break;
                case NavTab::Settings: renderSettingsTab(state); break;
            }
            ImGui::EndChild();
        }
        ImGui::End();

        bool connected = false;
        bool setupVisible = false;
        std::string overlayMsg;
        {
            std::lock_guard<std::mutex> lock(state.overlayMutex);
            connected = state.connected;
            setupVisible = state.setupOverlayVisible;
            overlayMsg = state.overlayMessage;
        }

        if (!connected) {
            renderConnectionOverlay(overlayMsg, winSize);
        } else if (setupVisible) {
            renderSetupOverlay(state, setupWiz, winSize);
        }

        ImGui::Render();
        int fbW = 0, fbH = 0;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        glViewport(0, 0, fbW, fbH);
        glClearColor(0.10f, 0.11f, 0.13f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    tray->shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

} // namespace waku
