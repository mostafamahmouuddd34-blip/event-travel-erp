#include "http/grants.h"

#include "core/validation.h"
#include "http/api.h"

#include <algorithm>

namespace erp::http {

using core::Scope;

namespace {

bool administers(const UserContext &ctx) { return ctx.permissions.scopeFor("roles.manage") == Scope::All; }

ApiError cannotGrant(const std::string &what) {
    return {drogon::k403Forbidden, "cannot_grant", "You cannot grant access you do not have: " + what};
}

}  // namespace

Grants parseGrants(const Json::Value &body, const std::string &field) {
    Grants out;
    if (!body.isMember(field) || body[field].isNull()) {
        return out;
    }
    const Json::Value &value = body[field];
    if (!value.isObject()) {
        throw ApiError::badRequest("invalid_field", field + " must map permissions to a reach");
    }
    for (const auto &key : value.getMemberNames()) {
        const auto scope = value[key].isString() ? core::scopeFromName(value[key].asString()) : std::nullopt;
        if (!core::isPermissionKey(key) || !scope) {
            throw ApiError::badRequest("invalid_field",
                                       field + ": " + key + " needs a reach of own, team, department or all");
        }
        out[key] = *scope;
    }
    return out;
}

Json::Value grantsJson(const Grants &grants) {
    Json::Value out(Json::objectValue);
    for (const auto &[key, scope] : grants) out[key] = std::string(core::scopeName(scope));
    return out;
}

drogon::Task<> checkKnownPermissions(const drogon::orm::DbClientPtr &db, const Grants &grants) {
    if (grants.empty()) co_return;
    std::vector<std::string> keys;
    for (const auto &[key, scope] : grants) keys.push_back(key);
    // Keys passed isPermissionKey, so they hold only a-z, _ and dots.
    const auto rows =
        co_await db->execSqlCoro("SELECT count(*)::int AS n FROM permissions WHERE key = ANY($1::text[])",
                                 pgTextArray(keys));
    if (rows[0]["n"].as<int>() != static_cast<int>(keys.size())) {
        throw ApiError::badRequest("unknown_permission", "One or more permissions do not exist");
    }
}

void checkCanGrantPermissions(const UserContext &ctx, const Grants &grants) {
    if (administers(ctx)) return;
    for (const auto &[key, scope] : grants) {
        if (ctx.permissions.scopeFor(key) < scope) throw cannotGrant(key);
    }
}

drogon::Task<> checkCanGrantRoles(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                  const std::vector<std::string> &codes) {
    if (codes.empty()) co_return;
    const auto roles =
        co_await db->execSqlCoro("SELECT count(*)::int AS n FROM roles WHERE code = ANY($1::text[])", pgTextArray(codes));
    if (roles[0]["n"].as<int>() != static_cast<int>(codes.size())) {
        throw ApiError::badRequest("unknown_role", "One or more roles do not exist");
    }
    const bool grantsOwner = std::find(codes.begin(), codes.end(), "owner") != codes.end();
    if (grantsOwner && !co_await isOwner(db, ctx.userId)) {
        throw cannotGrant("the Owner role");
    }
    if (administers(ctx)) co_return;
    const auto grants = co_await db->execSqlCoro(
        "SELECT rp.permission_key, max(rp.scope)::int AS scope FROM role_permissions rp "
        "JOIN roles r ON r.id = rp.role_id WHERE r.code = ANY($1::text[]) GROUP BY rp.permission_key",
        pgTextArray(codes));
    for (const auto &row : grants) {
        const auto key = row["permission_key"].as<std::string>();
        if (static_cast<int>(ctx.permissions.scopeFor(key)) < row["scope"].as<int>()) throw cannotGrant(key);
    }
}

drogon::Task<bool> isOwner(const drogon::orm::DbClientPtr &db, const std::string &userId) {
    const auto rows = co_await db->execSqlCoro(
        "SELECT 1 FROM user_roles ur JOIN roles r ON r.id = ur.role_id WHERE ur.user_id = $1::uuid AND r.code = 'owner'",
        userId);
    co_return !rows.empty();
}

drogon::Task<> protectOwner(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                            const std::string &targetUserId) {
    if (targetUserId == ctx.userId) co_return;
    if (co_await isOwner(db, targetUserId) && !co_await isOwner(db, ctx.userId)) {
        throw ApiError(drogon::k403Forbidden, "owner_protected", "Only an Owner can change an Owner's account");
    }
}

std::string pgTextArray(const std::vector<std::string> &codes) {
    std::string out = "{";
    for (std::size_t i = 0; i < codes.size(); ++i) {
        out += (i ? "," : "") + codes[i];
    }
    return out + "}";
}

}  // namespace erp::http
