#pragma once

namespace waku {

struct AppPrefs {
    bool startMinimized = false;
};

AppPrefs loadPrefs();
void savePrefs(const AppPrefs& prefs);

} // namespace waku
