#include "core/config.h"

#include <cstdlib>
#include <stdexcept>

namespace erp::core {
namespace {
std::string env(const char *name, const std::string &fallback) {
    const char *value = std::getenv(name);
    return value && *value ? std::string(value) : fallback;
}

long envInt(const char *name, long fallback, long min, long max) {
    const char *value = std::getenv(name);
    if (!value || !*value) {
        return fallback;
    }
    char *end = nullptr;
    const long parsed = std::strtol(value, &end, 10);
    if (*end != '\0' || parsed < min || parsed > max) {
        throw std::invalid_argument(std::string("invalid value for ") + name);
    }
    return parsed;
}

std::string quoteConnValue(const std::string &value) {
    std::string out = "'";
    for (char c : value) {
        if (c == '\'' || c == '\\') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    out.push_back('\'');
    return out;
}
}  // namespace

Config Config::fromEnvironment() {
    Config c;
    c.dbHost = env("ERP_DB_HOST", c.dbHost);
    c.dbPort = static_cast<unsigned short>(envInt("ERP_DB_PORT", c.dbPort, 1, 65535));
    c.dbName = env("ERP_DB_NAME", c.dbName);
    c.dbUser = env("ERP_DB_USER", c.dbUser);
    c.dbPassword = env("ERP_DB_PASSWORD", c.dbPassword);
    c.dbConnections = static_cast<size_t>(envInt("ERP_DB_CONNECTIONS", 8, 1, 256));
    c.httpHost = env("ERP_HTTP_HOST", c.httpHost);
    c.httpPort = static_cast<unsigned short>(envInt("ERP_HTTP_PORT", c.httpPort, 1, 65535));
    c.threads = static_cast<size_t>(envInt("ERP_THREADS", 0, 0, 256));
    c.webRoot = env("ERP_WEB_ROOT", c.webRoot);
    c.sessionHours = static_cast<int>(envInt("ERP_SESSION_HOURS", c.sessionHours, 1, 24 * 30));
    c.maxFailedLogins = static_cast<int>(envInt("ERP_MAX_FAILED_LOGINS", c.maxFailedLogins, 1, 100));
    c.lockoutMinutes = static_cast<int>(envInt("ERP_LOCKOUT_MINUTES", c.lockoutMinutes, 1, 1440));
    return c;
}

std::string Config::pgConnectionString() const {
    return "host=" + quoteConnValue(dbHost) + " port=" + std::to_string(dbPort) +
           " dbname=" + quoteConnValue(dbName) + " user=" + quoteConnValue(dbUser) +
           " password=" + quoteConnValue(dbPassword);
}

}  // namespace erp::core
