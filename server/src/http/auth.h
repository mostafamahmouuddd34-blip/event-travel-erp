#pragma once

#include "core/permissions.h"

#include <drogon/HttpRequest.h>
#include <drogon/utils/coroutine.h>

#include <memory>
#include <optional>
#include <string>

namespace erp::http {

// The signed-in user for one request, with their effective permissions.
struct UserContext {
    std::string userId;
    std::string sessionId;
    std::string email;
    std::string fullName;
    std::string locale;
    std::optional<int> departmentId;
    core::PermissionSet permissions;

    // Throws 403 unless the user holds `permission` with at least `minimum` scope.
    core::Scope require(const std::string &permission,
                        core::Scope minimum = core::Scope::Own) const;
};

// Resolves the bearer token on the request; throws 401 when absent, unknown, expired or revoked.
drogon::Task<std::shared_ptr<UserContext>> requireUser(const drogon::HttpRequestPtr &req);

// Loads the effective permission set of a user from their roles.
drogon::Task<core::PermissionSet> loadPermissions(const std::string &userId);

}  // namespace erp::http
