#include "core/config.h"

#include <gtest/gtest.h>

#include <cstdlib>

using erp::core::Config;

TEST(Config, ReadsEnvironmentAndRejectsBadNumbers) {
    setenv("ERP_HTTP_PORT", "9090", 1);
    setenv("ERP_DB_PASSWORD", "it's secret", 1);
    const auto cfg = Config::fromEnvironment();
    EXPECT_EQ(cfg.httpPort, 9090);
    EXPECT_NE(cfg.pgConnectionString().find("password='it\\'s secret'"), std::string::npos);

    setenv("ERP_HTTP_PORT", "not-a-port", 1);
    EXPECT_THROW(Config::fromEnvironment(), std::invalid_argument);
    unsetenv("ERP_HTTP_PORT");
    unsetenv("ERP_DB_PASSWORD");
}
