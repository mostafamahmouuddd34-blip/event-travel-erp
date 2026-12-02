#include "http/settings.h"

namespace erp::http {
namespace {
core::Config g_config;
}

void setSettings(const core::Config &config) { g_config = config; }
const core::Config &settings() { return g_config; }

}  // namespace erp::http
