#include "core/password.h"

#include <argon2.h>
#include <openssl/rand.h>

#include <array>
#include <stdexcept>
#include <vector>

namespace erp::core {
namespace {
// OWASP-recommended Argon2id baseline: 19 MiB memory, 2 iterations, 1 lane.
constexpr uint32_t kTimeCost = 2;
constexpr uint32_t kMemoryKiB = 19 * 1024;
constexpr uint32_t kParallelism = 1;
constexpr size_t kSaltLen = 16;
constexpr size_t kHashLen = 32;
}  // namespace

std::string hashPassword(const std::string &password) {
    std::array<unsigned char, kSaltLen> salt{};
    if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1) {
        throw std::runtime_error("random generator failure");
    }
    const size_t encodedLen = argon2_encodedlen(kTimeCost, kMemoryKiB, kParallelism,
                                                kSaltLen, kHashLen, Argon2_id);
    std::vector<char> encoded(encodedLen);
    const int rc = argon2id_hash_encoded(kTimeCost, kMemoryKiB, kParallelism, password.data(),
                                         password.size(), salt.data(), salt.size(), kHashLen,
                                         encoded.data(), encoded.size());
    if (rc != ARGON2_OK) {
        throw std::runtime_error(argon2_error_message(rc));
    }
    return std::string(encoded.data());
}

bool verifyPassword(const std::string &password, const std::string &encodedHash) {
    if (encodedHash.rfind("$argon2id$", 0) != 0) {
        return false;
    }
    return argon2id_verify(encodedHash.c_str(), password.data(), password.size()) == ARGON2_OK;
}

std::optional<std::string> checkPasswordPolicy(const std::string &password) {
    if (password.size() < 12) {
        return "password_too_short";
    }
    if (password.size() > 256) {
        return "password_too_long";
    }
    return std::nullopt;
}

}  // namespace erp::core
