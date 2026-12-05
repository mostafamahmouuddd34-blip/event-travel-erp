#pragma once

#include <string>

namespace erp::core {

bool isPlausibleEmail(const std::string &email);
// A sign-in name: 3 to 40 characters of a-z, 0-9, dot, dash or underscore, starting with a
// letter or digit. Never contains '@', so it cannot be mistaken for an email address.
bool isValidUsername(const std::string &username);
// A permission key such as "bookings.write" or "pricing.cost.read": lower-case words and dots.
bool isPermissionKey(const std::string &key);
bool isSupportedLocale(const std::string &locale);
bool isUuid(const std::string &value);
std::string toLower(std::string value);
std::string trim(const std::string &value);

}  // namespace erp::core
