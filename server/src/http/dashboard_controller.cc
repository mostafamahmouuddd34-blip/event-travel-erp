#include "http/dashboard_controller.h"

#include "http/api.h"
#include "http/auth.h"

namespace erp::http {
namespace {

using core::Scope;

// Shared scope rule over users `u`: $1 caller id, $2 caller department ('' = none), $3 scope.
const char *kUserScope =
    "(CASE $3::int WHEN 4 THEN TRUE "
    " WHEN 3 THEN (u.department_id = NULLIF($2, '')::int OR u.id = $1::uuid) "
    " WHEN 2 THEN (u.manager_id = $1::uuid OR u.id = $1::uuid) "
    " ELSE u.id = $1::uuid END)";

const char *kIso = "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'";

std::string iso(const std::string &column) {
    return "to_char(" + column + " AT TIME ZONE 'UTC', " + kIso + ")";
}

Json::Value nullable(const drogon::orm::Field &f) {
    return f.isNull() ? Json::Value() : Json::Value(f.as<std::string>());
}

Json::Value activityRows(const drogon::orm::Result &rows) {
    Json::Value list(Json::arrayValue);
    for (const auto &row : rows) {
        Json::Value a;
        a["id"] = row["id"].as<std::string>();
        a["action"] = row["action"].as<std::string>();
        a["entity_type"] = row["entity_type"].as<std::string>();
        a["entity_id"] = nullable(row["entity_id"]);
        a["actor_name"] = nullable(row["actor_name"]);
        a["occurred_at"] = row["occurred_at"].as<std::string>();
        list.append(a);
    }
    return list;
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> DashboardController::get(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    auto db = drogon::app().getDbClient();
    const std::string dept = ctx->departmentId ? std::to_string(*ctx->departmentId) : "";
    Json::Value out;

    // --- Always: who I am and what I did recently -------------------------------------------
    const auto me = co_await db->execSqlCoro(
        "SELECT u.full_name, d.code AS department, " + iso("u.last_login_at") +
            " AS last_login_at, "
            "COALESCE(json_agg(r.code ORDER BY r.code) FILTER (WHERE r.code IS NOT NULL), "
            "'[]')::text AS roles, "
            "(SELECT " + iso("s.expires_at") + " FROM sessions s WHERE s.id = $2::uuid) "
            "  AS session_expires_at "
            "FROM users u LEFT JOIN departments d ON d.id = u.department_id "
            "LEFT JOIN user_roles ur ON ur.user_id = u.id LEFT JOIN roles r ON r.id = ur.role_id "
            "WHERE u.id = $1::uuid GROUP BY u.id, d.code",
        ctx->userId, ctx->sessionId);
    out["me"]["full_name"] = me[0]["full_name"].as<std::string>();
    out["me"]["department"] = nullable(me[0]["department"]);
    out["me"]["last_login_at"] = nullable(me[0]["last_login_at"]);
    out["me"]["session_expires_at"] = nullable(me[0]["session_expires_at"]);
    out["me"]["roles"] = parseJson(me[0]["roles"].as<std::string>());

    const auto mine = co_await db->execSqlCoro(
        "SELECT a.id::text AS id, a.action, a.entity_type, a.entity_id, NULL::text AS actor_name, " +
            iso("a.occurred_at") +
            " AS occurred_at FROM audit_log a WHERE a.actor_user_id = $1::uuid "
            "ORDER BY a.id DESC LIMIT 8",
        ctx->userId);
    out["my_activity"] = activityRows(mine);

    // Access summary: modules the user can open, with the widest scope held in each.
    Json::Value access(Json::objectValue);
    for (const auto &[key, scope] : ctx->permissions.all()) {
        const std::string module = key.substr(0, key.find('.'));
        const std::string current = access.get(module, "").asString();
        const std::string name(core::scopeName(scope));
        static const std::vector<std::string> order = {"own", "team", "department", "all"};
        auto rank = [&](const std::string &s) {
            return std::find(order.begin(), order.end(), s) - order.begin();
        };
        if (current.empty() || rank(name) > rank(current)) {
            access[module] = name;
        }
    }
    out["access"] = access;

    // --- People (users.read) -------------------------------------------------------------------
    if (const Scope scope = ctx->permissions.scopeFor("users.read"); scope != Scope::None) {
        const std::string s = std::to_string(static_cast<int>(scope));
        const auto totals = co_await db->execSqlCoro(
            std::string("SELECT count(*)::int AS total, "
                        "count(*) FILTER (WHERE u.is_active)::int AS active, "
                        "count(*) FILTER (WHERE u.locked_until > now())::int AS locked, "
                        "count(*) FILTER (WHERE u.last_login_at > now() - interval '7 days')::int "
                        "  AS signed_in_7d "
                        "FROM users u WHERE ") + kUserScope,
            ctx->userId, dept, s);
        Json::Value people;
        people["scope"] = std::string(core::scopeName(scope));
        people["total"] = totals[0]["total"].as<int>();
        people["active"] = totals[0]["active"].as<int>();
        people["locked"] = totals[0]["locked"].as<int>();
        people["signed_in_7d"] = totals[0]["signed_in_7d"].as<int>();

        const auto byDept = co_await db->execSqlCoro(
            std::string("SELECT COALESCE(d.code, 'none') AS department, count(*)::int AS n "
                        "FROM users u LEFT JOIN departments d ON d.id = u.department_id "
                        "WHERE u.is_active AND ") + kUserScope +
                " GROUP BY d.code, d.id ORDER BY d.id NULLS LAST",
            ctx->userId, dept, s);
        people["by_department"] = Json::Value(Json::arrayValue);
        for (const auto &row : byDept) {
            Json::Value d;
            d["department"] = row["department"].as<std::string>();
            d["count"] = row["n"].as<int>();
            people["by_department"].append(d);
        }

        const auto recent = co_await db->execSqlCoro(
            "SELECT u.id, u.full_name, " + iso("u.last_login_at") +
                " AS last_login_at FROM users u WHERE u.is_active AND " + kUserScope +
                " ORDER BY u.last_login_at DESC NULLS LAST LIMIT 6",
            ctx->userId, dept, s);
        people["recently_active"] = Json::Value(Json::arrayValue);
        for (const auto &row : recent) {
            Json::Value p;
            p["id"] = row["id"].as<std::string>();
            p["full_name"] = row["full_name"].as<std::string>();
            p["last_login_at"] = nullable(row["last_login_at"]);
            people["recently_active"].append(p);
        }
        out["people"] = people;
    }

    // --- Roles (roles.read) --------------------------------------------------------------------
    if (ctx->permissions.allows("roles.read")) {
        const auto roles = co_await db->execSqlCoro(
            "SELECT r.code, count(u.id)::int AS n FROM roles r "
            "LEFT JOIN user_roles ur ON ur.role_id = r.id "
            "LEFT JOIN users u ON u.id = ur.user_id AND u.is_active "
            "GROUP BY r.id ORDER BY count(u.id) DESC, r.id");
        out["roles"] = Json::Value(Json::arrayValue);
        for (const auto &row : roles) {
            Json::Value r;
            r["code"] = row["code"].as<std::string>();
            r["active_users"] = row["n"].as<int>();
            out["roles"].append(r);
        }
    }

    // --- Security and activity (audit.read) -----------------------------------------------------
    if (const Scope scope = ctx->permissions.scopeFor("audit.read"); scope != Scope::None) {
        const std::string s = std::to_string(static_cast<int>(scope));
        const std::string auditScope =
            "(CASE $3::int WHEN 4 THEN TRUE "
            " WHEN 3 THEN u.department_id = NULLIF($2, '')::int "
            " ELSE a.actor_user_id = $1::uuid END)";
        const auto counts = co_await db->execSqlCoro(
            "SELECT "
            "count(*) FILTER (WHERE a.action = 'auth.login_failed')::int AS failed_24h, "
            "count(*) FILTER (WHERE a.action = 'auth.login')::int AS logins_24h, "
            "count(*) FILTER (WHERE a.action NOT LIKE 'auth.%')::int AS changes_24h "
            "FROM audit_log a LEFT JOIN users u ON u.id = a.actor_user_id "
            "WHERE a.occurred_at > now() - interval '24 hours' AND " + auditScope,
            ctx->userId, dept, s);
        Json::Value security;
        security["scope"] = std::string(core::scopeName(scope));
        security["failed_logins_24h"] = counts[0]["failed_24h"].as<int>();
        security["logins_24h"] = counts[0]["logins_24h"].as<int>();
        security["changes_24h"] = counts[0]["changes_24h"].as<int>();
        out["security"] = security;

        const auto recent = co_await db->execSqlCoro(
            "SELECT a.id::text AS id, a.action, a.entity_type, a.entity_id, "
            "u.full_name AS actor_name, " + iso("a.occurred_at") + " AS occurred_at "
            "FROM audit_log a LEFT JOIN users u ON u.id = a.actor_user_id WHERE " + auditScope +
                " ORDER BY a.id DESC LIMIT 10",
            ctx->userId, dept, s);
        out["recent_activity"] = activityRows(recent);
    }

    co_return jsonResponse(out);
}

}  // namespace erp::http
