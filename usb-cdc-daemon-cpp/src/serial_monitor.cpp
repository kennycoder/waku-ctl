#include "serial_monitor.hpp"
#include "platform/serial_port.hpp"
#include "protocol.hpp"

#include <chrono>
#include <iostream>

namespace waku {

namespace {
constexpr const char* kVid = "303A";
constexpr const char* kPid = "82E5";
constexpr int kReadTimeoutMs = 500;
} // namespace

SerialMonitor::SerialMonitor(AppState& state) : state_(state) {}

SerialMonitor::~SerialMonitor() {
    stop();
}

void SerialMonitor::start() {
    if (running_.exchange(true)) return;
    thread_ = std::thread(&SerialMonitor::run, this);
}

void SerialMonitor::stop() {
    running_.store(false);
    if (thread_.joinable()) {
        thread_.join();
    }
}

void SerialMonitor::run() {
    auto sleepInterruptible = [this](int totalMs) {
        for (int elapsed = 0; elapsed < totalMs && running_.load() && !state_.quitRequested.load(); elapsed += 100) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    };

    auto setOverlay = [this](bool connected, const std::string& msg) {
        std::lock_guard<std::mutex> lock(state_.overlayMutex);
        state_.connected = connected;
        if (!msg.empty()) {
            state_.overlayMessage = msg;
        }
    };

    auto port = createSerialPort();
    JsonStreamExtractor extractor;
    char readBuf[4096];

    while (running_.load() && !state_.quitRequested.load()) {
        state_.setWaitingForNetworks(false);
        setOverlay(false, "Establishing connection to waku-ctl, please wait...");

        std::string err;
        std::string portName = findDevicePort(kVid, kPid, err);
        if (portName.empty()) {
            setOverlay(false, "Error finding device, please connect and try again");
            std::cerr << "Error finding device: " << err << ". Retrying in 5 seconds...\n";
            sleepInterruptible(5000);
            continue;
        }

        if (!port->open(portName, 115200, err)) {
            setOverlay(false, "Error opening serial port, please try again");
            std::cerr << "Error opening serial port " << portName << ": " << err << ". Retrying in 5 seconds...\n";
            sleepInterruptible(5000);
            continue;
        }

        std::cout << "Successfully opened serial port " << portName << "\n";
        port->setDTR(true);
        port->setRTS(true);
        extractor.clear();

        // Request initial settings, RGB, and fan curves for Home dashboard
        state_.enqueueCommand("get-settings");
        state_.enqueueCommand("get-rgb");
        state_.enqueueCommand("get-curves");

        int staleRetries = 0;
        while (running_.load() && !state_.quitRequested.load()) {
            // Check backup timeout (5s)
            {
                std::lock_guard<std::mutex> lock(state_.backupMutex);
                if (state_.backupInProgress &&
                    std::chrono::steady_clock::now() - state_.backupRequestTime > std::chrono::seconds(5)) {
                    state_.backupInProgress = false;
                    state_.pendingBackupPath.clear();
                    state_.backupStatusMessage = "Backup timed out";
                }
            }

            // Flush outbound commands
            {
                std::deque<std::string> pending;
                {
                    std::lock_guard<std::mutex> lock(state_.cmdMutex);
                    pending.swap(state_.commandQueue);
                }
                for (const auto& cmd : pending) {
                    std::string line = cmd + "\n";
                    std::string wErr;
                    if (port->write(line.data(), line.size(), wErr) < 0) {
                        std::cerr << "Error sending command '" << cmd << "': " << wErr << "\n";
                    }
                }
            }

            std::string rErr;
            int n = port->read(readBuf, sizeof(readBuf), kReadTimeoutMs, rErr);
            if (n < 0) {
                state_.setWaitingForNetworks(false);
                setOverlay(false, "Serial port disconnected. Reconnecting...");
                std::cerr << "Serial read error on " << portName << ": " << rErr << "\n";
                port->close();
                sleepInterruptible(1000);
                break;
            }

            if (n > 0) {
                setOverlay(true, "");
                staleRetries = 0;
                extractor.feed(readBuf, static_cast<std::size_t>(n));
                for (const auto& obj : extractor.takeObjects()) {
                    dispatchJsonMessage(obj, state_);
                    staleRetries = 0;
                }
            } else {
                auto [isWaiting, timedOut] = state_.checkNetworksScanWaiting(std::chrono::seconds(20));
                if (isWaiting) {
                    staleRetries = 0;
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    continue;
                }
                if (timedOut) {
                    std::cerr << "Networks scan timed out after 20s\n";
                }

                ++staleRetries;
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (staleRetries >= 5) {
                    setOverlay(false, "Connection stale. Reconnecting...");
                    std::cerr << "Re-connecting after " << staleRetries << " stale retries\n";
                    port->close();
                    break;
                }
            }
        }
    }

    port->close();
}

} // namespace waku
