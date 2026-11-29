#pragma once

#include <functional>
#include <memory>

namespace waku {

class SystemTray {
public:
    virtual ~SystemTray() = default;
    virtual bool init(std::function<void()> onOpen, std::function<void()> onQuit) = 0;
    virtual void pollEvents() = 0;
    virtual void shutdown() = 0;
};

std::unique_ptr<SystemTray> createSystemTray();

} // namespace waku
