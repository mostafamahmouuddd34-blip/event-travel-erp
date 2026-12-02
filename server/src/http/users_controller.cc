#include "http/users_controller.h"

#include "core/password.h"
#include "core/validation.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"

#include <algorithm>
#include <set>

namespace erp::http {
namespace {

using core::Scope;

// One query shape for every read, so each list and lookup applies the same scope rule:
//   $1 caller id, $2 caller department id ('' = none), $3 caller scope (1 own .. 4 all).
const std::string kUserSelect =
    "SELECT u.id, u.email, u.full_name, u.locale, u.is_active, u.manager_id, "
    "       d.code AS department_code, "
    "       to_char(u.last_login_at AT TIME ZONE 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') "
    "         AS last_login_at, "
    "       to_char(u.created_at AT TIME ZONE 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') "
    "         AS created_at, "
    "       COALESCE(json_agg(r.code ORDER BY r.code) FILTER (WHERE r.code IS NOT NULL), "
    "                '[]')::text AS roles "
    "FROM users u "
    "LEFT JOIN departments d ON d.id = u.department_id "
    "LEFT JOIN user_roles ur ON ur.user_id = u.id "
    "LEFT JOIN roles r ON r.id = ur.role_id "
    "WHERE (CASE $3::int "
    "         WHEN 4 THEN TRUE "
    "         WHEN 3 THEN (u.department_id = NULLIF($2, '')::int OR u.id = $1::uuid) "
    "         WHEN 2 THEN (u.manager_id = $1::uuid OR u.id = $1::uuid) "
    "         ELSE u.id = $1::uuid END) ";

const std::string kUserGroup = " GROUP BY u.id, d.code ";

Json::Value userJson(const drogon::orm::Row &row) {
    Json::Value u;
    u["id"] = row["id"].as<std::string>();
    u["email"] = row["email"].as<std::string>();
    u["full_name"] = row["full_name"].as<std::string>();
    u["locale"] = row["locale"].as<std::string>();
    u["is_active"] = row["is_active"].as<bool>();
    u["manager_id"] = row["manager_id"].isNull() ? Json::Value()
                                                 : Json::Value(row["manager_id"].as<std::string>());
    u["department"] = row["department_code"].isNull()
                          ? Json::Value()
                          : Json::Value(row["department_code"].as<std::string>());
    u["last_login_at"] = row["last_login_at"].isNull()
                             ? Json::Value()
                             : Json::Value(row["last_login_at"].as<std::string>());
    u["created_at"] = row["created_at"].as<std::string>();
    u["roles"] = parseJson(row["roles"].as<std::string>());
    return u;
}

std::string deptParam(const UserContext &ctx) {
    return ctx.departmentId ? std::to_string(*ctx.departmentId) : std::string();
}

std::string scopeParam(Scope scope) { return std::to_string(static_cast<int>(scope)); }

drogon::Task<Json::Value> fetchUser(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                    Scope scope, const std::string &id) {
    const auto rows = co_await db->execSqlCoro(kUserSelect + " AND u.id = $4::uuid " + kUserGroup,
                                               ctx.userId, deptParam(ctx), scopeParam(scope), id);
    if (rows.empty()) {
        throw ApiError::notFound("User");
    }
    co_return userJson(rows[0]);
}

// Reads and validates "roles": a list of role codes, each [a-z_], no duplicates.
std::optional<std::vector<std::string>> parseRoleCodes(const Json::Value &body) {
    if (!body.isMember("roles")) {
        return std::nullopt;
    }
    if (!body["roles"].isArray()) {
        throw ApiError::badRequest("invalid_field", "roles must be a list of role codes");
    }
    std::set<std::string> codes;
    for (const auto &item : body["roles"]) {
        const std::string code = item.isString() ? item.asString() : std::string();
        if (code.empty() || !std::all_of(code.begin(), code.end(), [](char c) {
                return (c >= 'a' && c <= 'z') || c == '_';
            })) {
            throw ApiError::badRequest("invalid_field", "roles must be a list of role codes");
        }
        codes.insert(code);
    }
    return std::vector<std::string>(codes.begin(), codes.end());
}

std::string pgTextArray(const std::vector<std::string> &codes) {
    // Codes are already restricted to [a-z_], so no quoting is needed.
    std::string out = "{";
    for (size_t i = 0; i < codes.size(); ++i) {
        out += (i ? "," : "") + codes[i];
    }
    return out + "}";
}

// A manager may only hand out access they hold themselves: every permission in the
// requested roles must be within the caller's own scope. Stops privilege escalation.
drogon::Task<> checkCanGrant(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                             const std::vector<std::string> &codes) {
    const auto roles = co_await db->execSqlCoro(
        "SELECT count(*)::int AS n FROM roles WHERE code = ANY($1::text[])", pgTextArray(codes));
    if (roles[0]["n"].as<int>() != static_cast<int>(codes.size())) {
        throw ApiError::badRequest("unknown_role", "One or more roles do not exist");
    }
    const auto grants = co_await db->execSqlCoro(
        "SELECT rp.permission_key, max(rp.scope)::int AS scope FROM role_permissions rp "
        "JOIN roles r ON r.id = rp.role_id WHERE r.code = ANY($1::text[]) "
        "GROUP BY rp.permission_key",
        pgTextArray(codes));
    for (const auto &row : grants) {
        const auto key = row["permission_key"].as<std::string>();
        if (static_cast<int>(ctx.permissions.scopeFor(key)) < row["scope"].as<int>()) {
            throw ApiError(drogon::k403Forbidden, "cannot_grant",
                           "You cannot grant access you do not have: " + key);
        }
    }
}

drogon::Task<> replaceRoles(const drogon::orm::DbClientPtr &db, const std::string &userId,
                            const std::vector<std::string> &codes) {
    co_await db->execSqlCoro("DELETE FROM user_roles WHERE user_id = $1::uuid", userId);
    co_await db->execSqlCoro(
        "INSERT INTO user_roles (user_id, role_id) "
        "SELECT $1::uuid, id FROM roles WHERE code = ANY($2::text[])",
        userId, pgTextArray(codes));
}

drogon::Task<std::string> departmentIdParam(const drogon::orm::DbClientPtr &db,
                                            const std::optional<std::string> &code) {
    if (!code || code->empty()) {
        co_return std::string();
    }
    const auto rows =
        co_await db->execSqlCoro("SELECT id FROM departments WHERE code = $1", *code);
    if (rows.empty()) {
        throw ApiError::badRequest("unknown_department", "Department does not exist");
    }
    co_return std::to_string(rows[0]["id"].as<int>());
}

std::optional<std::string> validManagerId(const Json::Value &body) {
    auto manager = optString(body, "manager_id");
    if (manager && !manager->empty() && !core::isUuid(*manager)) {
        throw ApiError::badRequest("invalid_field", "manager_id must be a user id");
    }
    return manager;
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> UsersController::list(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("users.read");
    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(kUserSelect + kUserGroup + " ORDER BY u.full_name",
                                               ctx->userId, deptParam(*ctx), scopeParam(scope));
    Json::Value out(Json::arrayValue);
    for (const auto &row : rows) {
        out.append(userJson(row));
    }
    Json::Value body;
    body["data"] = out;
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> UsersController::get(drogon::HttpRequestPtr req,
                                                           std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("users.read");
    if (!core::isUuid(id)) {
        throw ApiError::notFound("User");
    }
    co_return jsonResponse(co_await fetchUser(drogon::app().getDbClient(), *ctx, scope, id));
}

drogon::Task<drogon::HttpResponsePtr> UsersController::create(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("users.manage", Scope::All);
    const auto &body = requireJsonBody(req);

    const std::string email = core::toLower(core::trim(reqString(body, "email")));
    const std::string fullName = core::trim(reqString(body, "full_name"));
    const std::string password = reqString(body, "password");
    const std::string locale = optString(body, "locale").value_or("en");
    const auto manager = validManagerId(body);
    const auto roles = parseRoleCodes(body).value_or(std::vector<std::string>{});

    if (!core::isPlausibleEmail(email)) {
        throw ApiError::badRequest("invalid_email", "Email address is not valid");
    }
    if (!core::isSupportedLocale(locale)) {
        throw ApiError::badRequest("invalid_locale", "Locale must be en or ar");
    }
    if (auto problem = core::checkPasswordPolicy(password)) {
        throw ApiError::badRequest(*problem, "Password does not meet the policy");
    }

    auto db = drogon::app().getDbClient();
    co_await checkCanGrant(db, *ctx, roles);
    const std::string deptId = co_await departmentIdParam(db, optString(body, "department"));

    auto tx = TxGuard(co_await db->newTransactionCoro());
    const auto inserted = co_await tx->execSqlCoro(
        "INSERT INTO users (email, full_name, locale, password_hash, department_id, manager_id) "
        "VALUES ($1, $2, $3, $4, NULLIF($5, '')::smallint, NULLIF($6, '')::uuid) RETURNING id",
        email, fullName, locale, core::hashPassword(password), deptId, manager.value_or(""));
    const std::string id = inserted[0]["id"].as<std::string>();
    co_await replaceRoles(tx.get(), id, roles);
    const Json::Value after = co_await fetchUser(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId,
                                   .action = "user.create",
                                   .entityType = "user",
                                   .entityId = id,
                                   .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> UsersController::update(drogon::HttpRequestPtr req,
                                                              std::string id) {
    const auto ctx = co_await requireUser(req);
    ctx->require("users.manage", Scope::All);
    if (!core::isUuid(id)) {
        throw ApiError::notFound("User");
    }
    const auto &body = requireJsonBody(req);

    const auto fullName = optString(body, "full_name");
    const auto locale = optString(body, "locale");
    const auto department = optString(body, "department");
    const auto manager = validManagerId(body);
    const auto password = optString(body, "password");
    const auto roles = parseRoleCodes(body);
    std::optional<bool> isActive;
    if (body.isMember("is_active")) {
        if (!body["is_active"].isBool()) {
            throw ApiError::badRequest("invalid_field", "is_active must be true or false");
        }
        isActive = body["is_active"].asBool();
    }

    if (fullName && core::trim(*fullName).empty()) {
        throw ApiError::badRequest("invalid_field", "full_name cannot be empty");
    }
    if (locale && !core::isSupportedLocale(*locale)) {
        throw ApiError::badRequest("invalid_locale", "Locale must be en or ar");
    }
    if (password) {
        if (auto problem = core::checkPasswordPolicy(*password)) {
            throw ApiError::badRequest(*problem, "Password does not meet the policy");
        }
    }
    if (id == ctx->userId && isActive == false) {
        throw ApiError::badRequest("cannot_deactivate_self", "You cannot deactivate yourself");
    }
    if (manager && *manager == id) {
        throw ApiError::badRequest("invalid_field", "A user cannot manage themselves");
    }

    auto db = drogon::app().getDbClient();
    if (roles) {
        co_await checkCanGrant(db, *ctx, *roles);
    }
    const std::string deptId =
        department ? co_await departmentIdParam(db, department) : std::string();

    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM users WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchUser(tx.get(), *ctx, Scope::All, id);

    co_await tx->execSqlCoro(
        "UPDATE users SET "
        "  full_name     = COALESCE(NULLIF($2, ''), full_name), "
        "  locale        = COALESCE(NULLIF($3, ''), locale), "
        "  department_id = CASE WHEN $4::boolean THEN NULLIF($5, '')::smallint "
        "                       ELSE department_id END, "
        "  manager_id    = CASE WHEN $6::boolean THEN NULLIF($7, '')::uuid ELSE manager_id END, "
        "  is_active     = COALESCE(NULLIF($8, '')::boolean, is_active), "
        "  password_hash = COALESCE(NULLIF($9, ''), password_hash), "
        "  updated_at    = now() "
        "WHERE id = $1::uuid",
        id, fullName ? core::trim(*fullName) : std::string(), locale.value_or(""),
        std::string(department ? "true" : "false"), deptId,
        std::string(body.isMember("manager_id") ? "true" : "false"), manager.value_or(""),
        isActive ? std::string(*isActive ? "true" : "false") : std::string(),
        password ? core::hashPassword(*password) : std::string());
    if (roles) {
        co_await replaceRoles(tx.get(), id, *roles);
    }
    // Deactivation and password resets end the user's existing sessions immediately.
    if (isActive == false || password) {
        co_await tx->execSqlCoro(
            "UPDATE sessions SET revoked_at = now() WHERE user_id = $1::uuid AND revoked_at IS NULL",
            id);
    }

    const Json::Value after = co_await fetchUser(tx.get(), *ctx, Scope::All, id);
    Json::Value afterAudit = after;
    if (password) {
        afterAudit["password_reset"] = true;
    }
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId,
                                   .action = "user.update",
                                   .entityType = "user",
                                   .entityId = id,
                                   .before = before,
                                   .after = afterAudit,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

}  // namespace erp::http
