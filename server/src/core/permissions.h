#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace erp::core {

// Which records a permission reaches. Ordered: a wider scope includes the narrower ones.
enum class Scope : int { None = 0, Own = 1, Team = 2, Department = 3, All = 4 };

std::string_view scopeName(Scope scope);
std::optional<Scope> scopeFromInt(int value);
// "own", "team", "department" or "all"; nothing for anything else (including "none").
std::optional<Scope> scopeFromName(std::string_view name);

// The effective permissions of one user: the widest scope granted by any of their roles.
class PermissionSet {
  public:
    // Adds a grant; keeps the widest scope when the key is already present.
    void grant(const std::string &key, Scope scope);

    Scope scopeFor(std::string_view key) const;
    bool allows(std::string_view key, Scope minimum = Scope::Own) const;

    const std::unordered_map<std::string, Scope> &all() const { return grants_; }

  private:
    std::unordered_map<std::string, Scope> grants_;
};

}  // namespace erp::core
