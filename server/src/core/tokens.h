#pragma once

#include <string>

namespace erp::core {

// A random 256-bit session token, base64url encoded without padding.
std::string generateSessionToken();

// Lower-case hex SHA-256; only this digest of a token is stored in the database.
std::string sha256Hex(const std::string &input);

}  // namespace erp::core
