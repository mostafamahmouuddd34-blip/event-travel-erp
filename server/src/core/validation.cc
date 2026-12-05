#include "core/validation.h"

#include <algorithm>
#include <cctype>

namespace erp::core {

bool isValidUsername(const std::string &username) {
    if (username.size() < 3 || username.size() > 40) return false;
    const auto ok = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    if (!ok(username[0])) return false;
    for (char c : username) {
        if (!ok(c) && c != '.' && c != '_' && c != '-') return false;
    }
    return true;
}

bool isPermissionKey(const std::string &key) {
    if (key.empty() || key.size() > 64 || key.front() == '.' || key.back() == '.') return false;
    bool dot = false;
    for (std::size_t i = 0; i < key.size(); ++i) {
        const char c = key[i];
        if (c == '.') {
            if (key[i - 1] == '.') return false;
            dot = true;
        } else if (!((c >= 'a' && c <= 'z') || c == '_')) {
            return false;
        }
    }
    return dot;
}

bool isPlausibleEmail(const std::string &email) {
    if (email.size() < 3 || email.size() > 254) {
        return false;
    }
    const auto at = email.find('@');
    if (at == std::string::npos || at == 0 || email.find('@', at + 1) != std::string::npos) {
        return false;
    }
    const auto dot = email.find('.', at + 2);
    if (dot == std::string::npos || dot + 1 >= email.size()) {
        return false;
    }
    return std::none_of(email.begin(), email.end(),
                        [](unsigned char c) { return std::isspace(c) || std::iscntrl(c); });
}

bool isSupportedLocale(const std::string &locale) { return locale == "en" || locale == "ar"; }

bool isUuid(const std::string &value) {
    if (value.size() != 36) {
        return false;
    }
    for (size_t i = 0; i < value.size(); ++i) {
        const bool dash = (i == 8 || i == 13 || i == 18 || i == 23);
        if (dash ? value[i] != '-' : !std::isxdigit(static_cast<unsigned char>(value[i]))) {
            return false;
        }
    }
    return true;
}

std::string toLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string trim(const std::string &value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

}  // namespace erp::core
