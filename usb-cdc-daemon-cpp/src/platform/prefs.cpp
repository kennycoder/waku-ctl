#include "prefs.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace waku {

namespace {
std::filesystem::path getPrefsPath() {
#ifdef _WIN32
    const char* appdata = std::getenv("APPDATA");
    std::filesystem::path base = appdata ? appdata : ".";
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    std::filesystem::path base;
    if (xdg && *xdg) {
        base = xdg;
    } else {
        const char* home = std::getenv("HOME");
        base = std::filesystem::path(home ? home : ".") / ".config";
    }
#endif
    return base / "waku-ctl" / "prefs.json";
}
} // namespace

AppPrefs loadPrefs() {
    AppPrefs prefs;
    std::ifstream ifs(getPrefsPath());
    if (!ifs) return prefs;
    try {
        nlohmann::json j;
        ifs >> j;
        prefs.startMinimized = j.value("start_minimized", false);
    } catch (...) {
    }
    return prefs;
}

void savePrefs(const AppPrefs& prefs) {
    auto path = getPrefsPath();
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream ofs(path, std::ios::trunc);
    if (!ofs) return;
    nlohmann::json j = {{"start_minimized", prefs.startMinimized}};
    ofs << j.dump(2);
}

} // namespace waku
