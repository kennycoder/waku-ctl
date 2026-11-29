#include "file_dialog.hpp"
#include <array>
#include <cstdio>
#include <string>

namespace waku {

namespace {
std::string runCommandCapture(const std::string& cmd) {
    std::array<char, 512> buf{};
    std::string result;
    FILE* pipe = ::popen(cmd.c_str(), "r");
    if (!pipe) return {};
    while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
        result += buf.data();
    }
    int rc = ::pclose(pipe);
    if (rc != 0) return {};
    while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) {
        result.pop_back();
    }
    return result;
}
} // namespace

std::string showSaveFileDialog(const std::string& defaultName, const std::string&) {
    std::string out = runCommandCapture("zenity --file-selection --save --confirm-overwrite --filename='" + defaultName + "' 2>/dev/null");
    if (!out.empty()) return out;
    return runCommandCapture("kdialog --getsavefilename '" + defaultName + "' 2>/dev/null");
}

std::string showOpenFileDialog(const std::string&) {
    std::string out = runCommandCapture("zenity --file-selection 2>/dev/null");
    if (!out.empty()) return out;
    return runCommandCapture("kdialog --getopenfilename 2>/dev/null");
}

} // namespace waku
