#include "app_state.hpp"
#include "platform/prefs.hpp"
#include "platform/registry.hpp"
#include "platform/single_instance.hpp"
#include "serial_monitor.hpp"
#include "ui/ui_tabs.hpp"

#include <iostream>

int main() {
    auto lock = waku::createSingleInstanceLock();
    if (!lock->tryLock()) {
        std::cerr << "Another instance is already running. Exiting.\n";
        return 0;
    }

    waku::AppState state;
    auto prefs = waku::loadPrefs();
    state.startMinimized.store(prefs.startMinimized);

    waku::SerialMonitor monitor(state);
    monitor.start();

    int rc = waku::runMainGui(state);

    state.quitRequested.store(true);
    monitor.stop();
    waku::clearRegistry();

    return rc;
}
