#pragma once

#include <memory>

namespace waku {

class SingleInstanceLock {
public:
    virtual ~SingleInstanceLock() = default;
    virtual bool tryLock() = 0;
};

std::unique_ptr<SingleInstanceLock> createSingleInstanceLock();

} // namespace waku
