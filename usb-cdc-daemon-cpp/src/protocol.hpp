#pragma once

#include "app_state.hpp"
#include <string>
#include <vector>

namespace waku {

/// Extracts complete brace-balanced JSON objects from an incoming byte stream.
class JsonStreamExtractor {
public:
    void feed(const char* data, std::size_t len);
    std::vector<std::string> takeObjects();
    void clear();

private:
    std::string buffer_;
};

/// Parses a single JSON message from the device and updates AppState + HWiNFO64 registry.
void dispatchJsonMessage(const std::string& jsonStr, AppState& state);

} // namespace waku
