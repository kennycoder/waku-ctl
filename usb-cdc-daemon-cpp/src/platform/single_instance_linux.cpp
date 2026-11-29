#include "single_instance.hpp"
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace waku {

namespace {
class LinuxSingleInstanceLock final : public SingleInstanceLock {
public:
    ~LinuxSingleInstanceLock() override {
        if (fd_ >= 0) {
            ::flock(fd_, LOCK_UN);
            ::close(fd_);
        }
    }

    bool tryLock() override {
        fd_ = ::open("/tmp/waku-ctl.lock", O_CREAT | O_RDWR, 0666);
        if (fd_ < 0) return false;
        if (::flock(fd_, LOCK_EX | LOCK_NB) != 0) {
            ::close(fd_);
            fd_ = -1;
            return false;
        }
        return true;
    }

private:
    int fd_ = -1;
};
} // namespace

std::unique_ptr<SingleInstanceLock> createSingleInstanceLock() {
    return std::make_unique<LinuxSingleInstanceLock>();
}

} // namespace waku
