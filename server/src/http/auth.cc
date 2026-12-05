#include "http/auth.h"

#include "core/tokens.h"
#include "http/api.h"

#include <drogon/HttpAppFramework.h>

namespace erp::http {

core::Scope UserContext::require(const std::string &permission, core::Scope minimum) const {
    const core::Scope scope = permissions.scopeFor(permission);
    if (scope < minimum) {
        throw ApiError::forbidden(permission);
    }
    return scope;
}

drogon::Task<core::PermissionSet> loadPermissions(const std::string &userId) {
    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        // Roles plus extra grants to this person; the widest reach wins.
        "SELECT permission_key, max(scope)::int AS scope FROM ("
        "  SELECT rp.permission_key, rp.scope "
        "  FROM user_roles ur JOIN role_permissions rp ON rp.role_id = ur.role_id WHERE ur.user_id = $1::uuid "
        "  UNION ALL "
        "  SELECT up.permission_key, up.scope FROM user_permissions up WHERE up.user_id = $1::uuid"
        ") g GROUP BY permission_key",
        userId);
    core::PermissionSet set;
    for (const auto &row : rows) {
        if (auto scope = core::scopeFromInt(row["scope"].as<int>())) {
            set.grant(row["permission_key"].as<std::string>(), *scope);
        }
    }
    co_return set;
}

drogon::Task<std::shared_ptr<UserContext>> requireUser(const drogon::HttpRequestPtr &req) {
    static const std::string kAttr = "erp.user";
    if (req->attributes()->find(kAttr)) {
        co_return req->attributes()->get<std::shared_ptr<UserContext>>(kAttr);
    }

    const std::string &header = req->getHeader("authorization");
    static const std::string kPrefix = "Bearer ";
    if (header.size() <= kPrefix.size() || header.compare(0, kPrefix.size(), kPrefix) != 0) {
        throw ApiError::unauthorized();
    }
    const std::string token = header.substr(kPrefix.size());

    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        "SELECT s.id AS session_id, u.id AS user_id, u.email, u.full_name, u.locale, "
        "       u.department_id "
        "FROM sessions s JOIN users u ON u.id = s.user_id "
        "WHERE s.token_hash = $1 AND s.revoked_at IS NULL AND s.expires_at > now() "
        "  AND u.is_active",
        core::sha256Hex(token));
    if (rows.empty()) {
        throw ApiError::unauthorized();
    }

    auto ctx = std::make_shared<UserContext>();
    const auto &row = rows[0];
    ctx->sessionId = row["session_id"].as<std::string>();
    ctx->userId = row["user_id"].as<std::string>();
    ctx->email = row["email"].as<std::string>();
    ctx->fullName = row["full_name"].as<std::string>();
    ctx->locale = row["locale"].as<std::string>();
    if (!row["department_id"].isNull()) {
        ctx->departmentId = row["department_id"].as<int>();
    }
    ctx->permissions = co_await loadPermissions(ctx->userId);

    req->attributes()->insert(kAttr, ctx);
    co_return ctx;
}

}  // namespace erp::http
