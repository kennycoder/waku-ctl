#pragma once

#include "../models.hpp"

namespace waku {

void updateRegistry(const TelemetryData& telemetry);
void clearRegistry();

} // namespace waku
