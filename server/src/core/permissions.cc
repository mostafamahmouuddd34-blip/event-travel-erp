#include "core/permissions.h"

namespace erp::core {

std::string_view scopeName(Scope scope) {
    switch (scope) {
        case Scope::Own: return "own";
        case Scope::Team: return "team";
        case Scope::Department: return "department";
        case Scope::All: return "all";
        case Scope::None: break;
    }
    return "none";
}

std::optional<Scope> scopeFromInt(int value) {
    if (value < static_cast<int>(Scope::Own) || value > static_cast<int>(Scope::All)) {
        return std::nullopt;
    }
    return static_cast<Scope>(value);
}

std::optional<Scope> scopeFromName(std::string_view name) {
    for (Scope s : {Scope::Own, Scope::Team, Scope::Department, Scope::All}) {
        if (scopeName(s) == name) return s;
    }
    return std::nullopt;
}

void PermissionSet::grant(const std::string &key, Scope scope) {
    auto [it, inserted] = grants_.try_emplace(key, scope);
    if (!inserted && scope > it->second) {
        it->second = scope;
    }
}

Scope PermissionSet::scopeFor(std::string_view key) const {
    auto it = grants_.find(std::string(key));
    return it == grants_.end() ? Scope::None : it->second;
}

bool PermissionSet::allows(std::string_view key, Scope minimum) const {
    return scopeFor(key) >= minimum;
}

}  // namespace erp::core
