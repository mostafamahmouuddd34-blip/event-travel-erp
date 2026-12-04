#pragma once

#include <optional>
#include <string>

namespace erp::core {

// Argon2id password hashing (encoded PHC string, includes salt and parameters).
std::string hashPassword(const std::string &password);
bool verifyPassword(const std::string &password, const std::string &encodedHash);

// Returns an error code when the password breaks the policy, std::nullopt when it is acceptable.
std::optional<std::string> checkPasswordPolicy(const std::string &password);

}  // namespace erp::core
