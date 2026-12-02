#pragma once

#include <string>

namespace erp::core {

bool isPlausibleEmail(const std::string &email);
bool isSupportedLocale(const std::string &locale);
bool isUuid(const std::string &value);
std::string toLower(std::string value);
std::string trim(const std::string &value);

}  // namespace erp::core
