#include "core/validation.h"

#include <algorithm>
#include <cctype>

namespace erp::core {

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
