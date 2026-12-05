#include "http/auth_controller.h"

#include "core/password.h"
#include "core/tokens.h"
#include "core/validation.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/settings.h"

namespace erp::http {
namespace {

// Verifying against a fixed hash when the email is unknown keeps response time the same,
// so the endpoint does not reveal which emails have accounts.
const std::string &dummyHash() {
    static const std::string hash = core::hashPassword("not-a-real-password-placeholder");
    return hash;
}

ApiError invalidCredentials() {
    return {drogon::k401Unauthorized, "invalid_credentials", "Email, username or password is incorrect"};
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> AuthController::login(drogon::HttpRequestPtr req) {
    const auto &body = requireJsonBody(req);
    // "email" holds what the person typed: their email address or their username.
    const std::string email = core::toLower(core::trim(reqString(body, "email")));
    const std::string password = reqString(body, "password");
    const auto &cfg = settings();

    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        "SELECT id, password_hash, is_active, full_name, locale, must_change_password, "
        "       (locked_until IS NOT NULL AND locked_until > now()) AS locked "
        "FROM users WHERE lower(email) = $1 OR username = $1",
        email);

    if (rows.empty()) {
        core::verifyPassword(password, dummyHash());
        throw invalidCredentials();
    }
    const auto &user = rows[0];
    const std::string userId = user["id"].as<std::string>();

    if (user["locked"].as<bool>()) {
        throw ApiError(drogon::k423Locked, "account_locked",
                       "Too many failed attempts; try again later");
    }

    const bool passwordOk = core::verifyPassword(password, user["password_hash"].as<std::string>());
    if (!passwordOk || !user["is_active"].as<bool>()) {
        auto tx = TxGuard(co_await db->newTransactionCoro());
        co_await tx->execSqlCoro(
            "UPDATE users SET failed_logins = failed_logins + 1, "
            "  locked_until = CASE WHEN failed_logins + 1 >= $2::int "
            "                 THEN now() + make_interval(mins => $3::int) ELSE locked_until END "
            "WHERE id = $1::uuid",
            userId, std::to_string(cfg.maxFailedLogins), std::to_string(cfg.lockoutMinutes));
        co_await writeAudit(tx.get(), {.actorUserId = userId,
                                       .action = "auth.login_failed",
                                       .entityType = "user",
                                       .entityId = userId,
                                       .ip = clientIp(req)});
        co_await tx.commit();
        throw invalidCredentials();
    }

    const std::string token = core::generateSessionToken();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro(
        "UPDATE users SET failed_logins = 0, locked_until = NULL, last_login_at = now() "
        "WHERE id = $1::uuid",
        userId);
    const auto session = co_await tx->execSqlCoro(
        "INSERT INTO sessions (user_id, token_hash, expires_at, ip, user_agent) "
        "VALUES ($1::uuid, $2, now() + make_interval(hours => $3::int), $4, $5) "
        "RETURNING id, to_char(expires_at AT TIME ZONE 'UTC', "
        "  'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS expires_at",
        userId, core::sha256Hex(token), std::to_string(cfg.sessionHours), clientIp(req),
        req->getHeader("user-agent").substr(0, 512));
    co_await writeAudit(tx.get(), {.actorUserId = userId,
                                   .action = "auth.login",
                                   .entityType = "user",
                                   .entityId = userId,
                                   .ip = clientIp(req)});
    co_await tx.commit();

    Json::Value out;
    out["token"] = token;
    out["expires_at"] = session[0]["expires_at"].as<std::string>();
    out["user"]["id"] = userId;
    out["user"]["full_name"] = user["full_name"].as<std::string>();
    out["user"]["locale"] = user["locale"].as<std::string>();
    out["user"]["must_change_password"] = user["must_change_password"].as<bool>();
    co_return jsonResponse(out);
}

drogon::Task<drogon::HttpResponsePtr> AuthController::logout(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    auto db = drogon::app().getDbClient();
    co_await db->execSqlCoro("UPDATE sessions SET revoked_at = now() WHERE id = $1::uuid",
                             ctx->sessionId);
    co_await writeAudit(db, {.actorUserId = ctx->userId,
                             .action = "auth.logout",
                             .entityType = "user",
                             .entityId = ctx->userId,
                             .ip = clientIp(req)});
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k204NoContent);
    co_return resp;
}

drogon::Task<drogon::HttpResponsePtr> AuthController::me(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    Json::Value out;
    out["id"] = ctx->userId;
    out["email"] = ctx->email;
    out["full_name"] = ctx->fullName;
    out["locale"] = ctx->locale;
    out["department_id"] = ctx->departmentId ? Json::Value(*ctx->departmentId) : Json::Value();
    const auto extra = co_await drogon::app().getDbClient()->execSqlCoro(
        "SELECT username, job_title, must_change_password FROM users WHERE id = $1::uuid", ctx->userId);
    const auto &row = extra[0];
    out["username"] = row["username"].isNull() ? Json::Value() : Json::Value(row["username"].as<std::string>());
    out["job_title"] = row["job_title"].isNull() ? Json::Value() : Json::Value(row["job_title"].as<std::string>());
    out["must_change_password"] = row["must_change_password"].as<bool>();
    out["permissions"] = Json::Value(Json::objectValue);
    for (const auto &[key, scope] : ctx->permissions.all()) {
        out["permissions"][key] = std::string(core::scopeName(scope));
    }
    co_return jsonResponse(out);
}

// Self-service profile: display name and interface language.
drogon::Task<drogon::HttpResponsePtr> AuthController::updateMe(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto &body = requireJsonBody(req);
    const auto fullName = optString(body, "full_name");
    const auto locale = optString(body, "locale");
    if (fullName && core::trim(*fullName).empty()) {
        throw ApiError::badRequest("invalid_field", "full_name cannot be empty");
    }
    if (locale && !core::isSupportedLocale(*locale)) {
        throw ApiError::badRequest("invalid_locale", "Locale must be en or ar");
    }

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const auto updated = co_await tx->execSqlCoro(
        "UPDATE users SET full_name = COALESCE(NULLIF($2, ''), full_name), "
        "  locale = COALESCE(NULLIF($3, ''), locale), updated_at = now() "
        "WHERE id = $1::uuid RETURNING full_name, locale",
        ctx->userId, fullName ? core::trim(*fullName) : std::string(), locale.value_or(""));
    Json::Value before;
    before["full_name"] = ctx->fullName;
    before["locale"] = ctx->locale;
    Json::Value after;
    after["full_name"] = updated[0]["full_name"].as<std::string>();
    after["locale"] = updated[0]["locale"].as<std::string>();
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId,
                                   .action = "user.update_profile",
                                   .entityType = "user",
                                   .entityId = ctx->userId,
                                   .before = before,
                                   .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> AuthController::changePassword(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto &body = requireJsonBody(req);
    const std::string current = reqString(body, "current_password");
    const std::string next = reqString(body, "new_password");
    if (auto problem = core::checkPasswordPolicy(next)) {
        throw ApiError::badRequest(*problem, "New password does not meet the policy");
    }

    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        "SELECT password_hash FROM users WHERE id = $1::uuid", ctx->userId);
    if (rows.empty() || !core::verifyPassword(current, rows[0]["password_hash"].as<std::string>())) {
        throw invalidCredentials();
    }

    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro(
        "UPDATE users SET password_hash = $2, must_change_password = FALSE, updated_at = now() "
        "WHERE id = $1::uuid",
        ctx->userId, core::hashPassword(next));
    // Sign out every other session; keep the one making this request.
    co_await tx->execSqlCoro(
        "UPDATE sessions SET revoked_at = now() "
        "WHERE user_id = $1::uuid AND id <> $2::uuid AND revoked_at IS NULL",
        ctx->userId, ctx->sessionId);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId,
                                   .action = "auth.password_changed",
                                   .entityType = "user",
                                   .entityId = ctx->userId,
                                   .ip = clientIp(req)});
    co_await tx.commit();

    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k204NoContent);
    co_return resp;
}

}  // namespace erp::http
