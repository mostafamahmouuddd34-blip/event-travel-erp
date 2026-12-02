#pragma once

#include <string>

namespace erp::core {

// Runtime settings, read from environment variables (12-factor style).
struct Config {
    std::string dbHost = "127.0.0.1";
    unsigned short dbPort = 5432;
    std::string dbName = "erp";
    std::string dbUser = "erp";
    std::string dbPassword;
    size_t dbConnections = 8;

    std::string httpHost = "0.0.0.0";
    unsigned short httpPort = 8080;
    size_t threads = 0;  // 0 = one per CPU core

    std::string webRoot;  // folder with the built web app; empty = API only

    int sessionHours = 12;
    int maxFailedLogins = 5;
    int lockoutMinutes = 15;

    static Config fromEnvironment();
    std::string pgConnectionString() const;
};

}  // namespace erp::core
