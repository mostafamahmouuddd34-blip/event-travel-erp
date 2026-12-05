#include "http/roles_controller.h"

#include "core/validation.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/grants.h"
#include "http/records.h"

#include <random>

namespace erp::http {
namespace {

using core::Scope;

const char *kRoleSelect =
    "SELECT json_build_object('code', r.code, 'name', r.name, 'description', r.description, "
    "  'is_system', r.is_system, "
    "  'user_count', (SELECT count(*) FROM user_roles ur JOIN users u ON u.id = ur.user_id "
    "                 WHERE ur.role_id = r.id AND u.is_active), "
    "  'permissions', COALESCE((SELECT json_object_agg(rp.permission_key, "
    "       CASE rp.scope WHEN 1 THEN 'own' WHEN 2 THEN 'team' WHEN 3 THEN 'department' ELSE 'all' END) "
    "     FROM role_permissions rp WHERE rp.role_id = r.id), '{}'::json))::text "
    "FROM roles r ";

drogon::Task<Json::Value> fetchRole(const drogon::orm::DbClientPtr &db, const std::string &code) {
    const auto rows = co_await db->execSqlCoro(std::string(kRoleSelect) + "WHERE r.code = $1", code);
    if (rows.empty()) {
        throw ApiError::notFound("Role");
    }
    co_return firstJson(rows);
}

bool validCode(const std::string &code) {
    if (code.size() < 2 || code.size() > 40) return false;
    for (char c : code) {
        if (!((c >= 'a' && c <= 'z') || c == '_')) return false;
    }
    return true;
}

// "Visa Desk Agent" -> "visa_desk_agent". Letters outside a-z are dropped.
std::string codeFromName(const std::string &name) {
    std::string out;
    for (char c : core::toLower(name)) {
        if (c >= 'a' && c <= 'z') {
            out += c;
        } else if (!out.empty() && out.back() != '_') {
            out += '_';
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    if (out.size() < 2) {
        // A name in another script (Arabic, say) still needs a code: make one up.
        std::random_device rd;
        out = "role_";
        for (int i = 0; i < 8; ++i) out += static_cast<char>('a' + rd() % 26);
    }
    return out.substr(0, 40);
}

std::string textField(const Json::Value &body, const std::string &key, std::size_t max, bool required) {
    const auto value = optString(body, key.c_str());
    const std::string v = value ? core::trim(*value) : std::string();
    if ((required && v.empty()) || v.size() > max) {
        throw ApiError::badRequest("invalid_field", key + " must be 1 to " + std::to_string(max) + " characters");
    }
    return v;
}

drogon::Task<> replacePermissions(const drogon::orm::DbClientPtr &db, const std::string &code, const Grants &grants) {
    co_await db->execSqlCoro(
        "DELETE FROM role_permissions WHERE role_id = (SELECT id FROM roles WHERE code = $1)", code);
    for (const auto &[key, scope] : grants) {
        co_await db->execSqlCoro(
            "INSERT INTO role_permissions (role_id, permission_key, scope) "
            "SELECT id, $2, $3::smallint FROM roles WHERE code = $1",
            code, key, std::to_string(static_cast<int>(scope)));
    }
}

drogon::Task<> audit(const drogon::orm::DbClientPtr &db, const UserContext &ctx, const drogon::HttpRequestPtr &req,
                     const std::string &action, const std::string &code, const Json::Value &before,
                     const Json::Value &after) {
    co_await writeAudit(db, {.actorUserId = ctx.userId, .action = action, .entityType = "role", .entityId = code,
                             .before = before, .after = after, .ip = clientIp(req)});
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> RolesController::permissions(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("roles.read");
    const auto rows = co_await drogon::app().getDbClient()->execSqlCoro(
        "SELECT json_build_object('key', key, 'module', module, 'action', action, "
        "  'description', description)::text FROM permissions "
        "ORDER BY module, array_position(ARRAY['view','create','edit','delete','approve','assign'], action), key");
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> RolesController::list(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("roles.read");
    const auto rows =
        co_await drogon::app().getDbClient()->execSqlCoro(std::string(kRoleSelect) + "ORDER BY r.is_system DESC, r.id");
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> RolesController::create(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("roles.manage", Scope::All);
    const auto &body = requireJsonBody(req);
    const std::string name = textField(body, "name", 100, true);
    const std::string description = textField(body, "description", 300, false);
    std::string code = optString(body, "code").value_or("");
    const bool derived = code.empty();
    if (derived) code = codeFromName(name);
    if (!validCode(code)) {
        throw ApiError::badRequest("invalid_field", "The role needs a name with at least two letters (a-z)");
    }
    const Grants grants = parseGrants(body, "permissions");
    checkCanGrantPermissions(*ctx, grants);

    auto db = drogon::app().getDbClient();
    co_await checkKnownPermissions(db, grants);
    // The name must be new; a code made from it only needs to be unique, so it gets a suffix
    // when two names differ only in digits or punctuation ("Desk 1", "Desk 2").
    const auto sameName = co_await db->execSqlCoro("SELECT 1 FROM roles WHERE lower(name) = lower($1)", name);
    if (!sameName.empty()) {
        throw ApiError(drogon::k409Conflict, "role_exists", "A role with this name already exists");
    }
    auto tx = TxGuard(co_await db->newTransactionCoro());
    bool created = false;
    std::random_device rd;
    for (int attempt = 0; attempt < 5 && !created; ++attempt) {
        const auto inserted = co_await tx->execSqlCoro(
            "INSERT INTO roles (code, name, description, is_system) VALUES ($1, $2, $3, FALSE) "
            "ON CONFLICT (code) DO NOTHING RETURNING id",
            code, name, description);
        created = !inserted.empty();
        if (created || !derived) break;
        code = code.substr(0, 34) + "_";
        for (int i = 0; i < 5; ++i) code += static_cast<char>('a' + rd() % 26);
    }
    if (!created) {
        throw ApiError(drogon::k409Conflict, "role_exists", "A role with this name already exists");
    }
    co_await replacePermissions(tx.get(), code, grants);
    const Json::Value after = co_await fetchRole(tx.get(), code);
    co_await audit(tx.get(), *ctx, req, "role.create", code, Json::Value(), after);
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> RolesController::update(drogon::HttpRequestPtr req, std::string code) {
    const auto ctx = co_await requireUser(req);
    ctx->require("roles.manage", Scope::All);
    if (!validCode(code)) {
        throw ApiError::notFound("Role");
    }
    if (code == "owner") {
        throw ApiError(drogon::k403Forbidden, "role_protected", "The Owner role always has every permission");
    }
    const auto &body = requireJsonBody(req);
    const bool hasPermissions = body.isMember("permissions");
    const Grants grants = parseGrants(body, "permissions");
    checkCanGrantPermissions(*ctx, grants);
    const std::string name = body.isMember("name") ? textField(body, "name", 100, true) : std::string();
    const bool hasDescription = body.isMember("description");
    const std::string description = hasDescription ? textField(body, "description", 300, false) : std::string();

    auto db = drogon::app().getDbClient();
    co_await checkKnownPermissions(db, grants);
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM roles WHERE code = $1 FOR UPDATE", code);
    const Json::Value before = co_await fetchRole(tx.get(), code);
    // Taking permissions away is as sensitive as giving them: the caller must hold what is removed.
    if (hasPermissions) {
        Grants removed;
        for (const auto &key : before["permissions"].getMemberNames()) {
            if (const auto scope = core::scopeFromName(before["permissions"][key].asString())) removed[key] = *scope;
        }
        checkCanGrantPermissions(*ctx, removed);
    }
    co_await tx->execSqlCoro(
        "UPDATE roles SET name = COALESCE(NULLIF($2, ''), name), "
        "  description = CASE WHEN $3::boolean THEN $4 ELSE description END, updated_at = now() "
        "WHERE code = $1",
        code, name, std::string(hasDescription ? "true" : "false"), description);
    if (hasPermissions) {
        co_await replacePermissions(tx.get(), code, grants);
    }
    const Json::Value after = co_await fetchRole(tx.get(), code);
    co_await audit(tx.get(), *ctx, req, "role.update", code, before, after);
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> RolesController::remove(drogon::HttpRequestPtr req, std::string code) {
    const auto ctx = co_await requireUser(req);
    ctx->require("roles.manage", Scope::All);
    if (!validCode(code)) {
        throw ApiError::notFound("Role");
    }
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM roles WHERE code = $1 FOR UPDATE", code);
    const Json::Value before = co_await fetchRole(tx.get(), code);
    if (before["is_system"].asBool()) {
        throw ApiError(drogon::k409Conflict, "role_protected", "Built-in roles can be changed but not removed");
    }
    // Anyone holding it, active or not, keeps it until they are moved to another role.
    const auto holders = co_await tx->execSqlCoro(
        "SELECT count(*)::int AS n FROM user_roles ur JOIN roles r ON r.id = ur.role_id WHERE r.code = $1", code);
    if (holders[0]["n"].as<int>() > 0) {
        throw ApiError(drogon::k409Conflict, "role_in_use",
                       "Move the " + std::to_string(holders[0]["n"].as<int>()) +
                           " people who have this role to another role first");
    }
    co_await tx->execSqlCoro("DELETE FROM roles WHERE code = $1", code);
    co_await audit(tx.get(), *ctx, req, "role.delete", code, before, Json::Value());
    co_await tx.commit();
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k204NoContent);
    co_return resp;
}

}  // namespace erp::http
