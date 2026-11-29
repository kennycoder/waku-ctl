#pragma once

#include "app_state.hpp"
#include <atomic>
#include <thread>

namespace waku {

class SerialMonitor {
public:
    explicit SerialMonitor(AppState& state);
    ~SerialMonitor();

    void start();
    void stop();

private:
    void run();

    AppState& state_;
    std::atomic<bool> running_{false};
    std::thread thread_;
};

} // namespace waku
