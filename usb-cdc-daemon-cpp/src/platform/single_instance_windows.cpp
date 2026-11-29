#include "single_instance.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace waku {

namespace {
class WindowsSingleInstanceLock final : public SingleInstanceLock {
public:
    ~WindowsSingleInstanceLock() override {
        if (mutex_) {
            ReleaseMutex(mutex_);
            CloseHandle(mutex_);
        }
    }

    bool tryLock() override {
        mutex_ = CreateMutexW(nullptr, TRUE, L"Local\\waku-ctl-lock");
        if (!mutex_) return false;
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(mutex_);
            mutex_ = nullptr;
            return false;
        }
        return true;
    }

private:
    HANDLE mutex_ = nullptr;
};
} // namespace

std::unique_ptr<SingleInstanceLock> createSingleInstanceLock() {
    return std::make_unique<WindowsSingleInstanceLock>();
}

} // namespace waku
