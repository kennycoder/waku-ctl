#pragma once

#include <string>

namespace waku {

/// Opens a native Save File dialog; returns empty string if cancelled or unavailable.
std::string showSaveFileDialog(const std::string& defaultName, const std::string& filterDesc);

/// Opens a native Open File dialog; returns empty string if cancelled or unavailable.
std::string showOpenFileDialog(const std::string& filterDesc);

} // namespace waku
