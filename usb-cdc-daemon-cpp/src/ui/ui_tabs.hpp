#pragma once

#include "../app_state.hpp"

namespace waku {

void renderHomeTab(AppState& state);
void renderCurvesTab(AppState& state);
void renderRgbTab(AppState& state);
void renderSettingsTab(AppState& state);

int runMainGui(AppState& state);

} // namespace waku
