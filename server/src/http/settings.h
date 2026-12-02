#pragma once

#include "core/config.h"

namespace erp::http {

// Process-wide configuration, set once at startup before the server runs.
void setSettings(const core::Config &config);
const core::Config &settings();

}  // namespace erp::http
