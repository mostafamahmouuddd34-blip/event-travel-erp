#include "http/admin_controller.h"

#include "core/validation.h"
#include "http/api.h"
#include "http/auth.h"

#include <cstdlib>

namespace erp::http {

drogon::Task<drogon::HttpResponsePtr> AdminController::health(drogon::HttpRequestPtr) {
    Json::Value out;
    try {
        co_await drogon::app().getDbClient()->execSqlCoro("SELECT 1");
        out["status"] = "ok";
        out["database"] = "ok";
        co_return jsonResponse(out);
    } catch (const std::exception &) {
        out["status"] = "degraded";
        out["database"] = "unreachable";
    }
    co_return jsonResponse(out, drogon::k503ServiceUnavailable);
}

drogon::Task<drogon::HttpResponsePtr> AdminController::departments(drogon::HttpRequestPtr req) {
    co_await requireUser(req);
    const auto rows = co_await drogon::app().getDbClient()->execSqlCoro(
        "SELECT id, code, name_en, name_ar FROM departments ORDER BY id");
    Json::Value data(Json::arrayValue);
    for (const auto &row : rows) {
        Json::Value d;
        d["id"] = row["id"].as<int>();
        d["code"] = row["code"].as<std::string>();
        d["name"]["en"] = row["name_en"].as<std::string>();
        d["name"]["ar"] = row["name_ar"].as<std::string>();
        data.append(d);
    }
    Json::Value out;
    out["data"] = data;
    co_return jsonResponse(out);
}

drogon::Task<drogon::HttpResponsePtr> AdminController::roles(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("roles.read");
    const auto rows = co_await drogon::app().getDbClient()->execSqlCoro(
        "SELECT r.code, r.name, r.description, r.is_system, "
        "       COALESCE(json_object_agg(rp.permission_key, "
        "         CASE rp.scope WHEN 1 THEN 'own' WHEN 2 THEN 'team' "
        "                       WHEN 3 THEN 'department' ELSE 'all' END) "
        "         FILTER (WHERE rp.permission_key IS NOT NULL), '{}')::text AS permissions "
        "FROM roles r LEFT JOIN role_permissions rp ON rp.role_id = r.id "
        "GROUP BY r.id ORDER BY r.id");
    Json::Value data(Json::arrayValue);
    for (const auto &row : rows) {
        Json::Value r;
        r["code"] = row["code"].as<std::string>();
        r["name"] = row["name"].as<std::string>();
        r["description"] = row["description"].as<std::string>();
        r["is_system"] = row["is_system"].as<bool>();
        r["permissions"] = parseJson(row["permissions"].as<std::string>());
        data.append(r);
    }
    Json::Value out;
    out["data"] = data;
    co_return jsonResponse(out);
}

drogon::Task<drogon::HttpResponsePtr> AdminController::audit(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const core::Scope scope = ctx->require("audit.read");

    const std::string entityType = req->getParameter("entity_type");
    const std::string entityId = req->getParameter("entity_id");
    const std::string beforeId = req->getParameter("before_id");
    int limit = 50;
    if (const auto &raw = req->getParameter("limit"); !raw.empty()) {
        limit = std::atoi(raw.c_str());
        if (limit < 1 || limit > 500) {
            throw ApiError::badRequest("invalid_limit", "limit must be between 1 and 500");
        }
    }
    if (!beforeId.empty() && beforeId.find_first_not_of("0123456789") != std::string::npos) {
        throw ApiError::badRequest("invalid_field", "before_id must be a number");
    }

    // Scope: all = everything; department = actions by people in the caller's department;
    // otherwise only the caller's own actions.
    const auto rows = co_await drogon::app().getDbClient()->execSqlCoro(
        "SELECT a.id, a.action, a.entity_type, a.entity_id, a.actor_user_id, "
        "       u.full_name AS actor_name, a.before_data::text AS before_data, "
        "       a.after_data::text AS after_data, a.ip, "
        "       to_char(a.occurred_at AT TIME ZONE 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS.MS\"Z\"') "
        "         AS occurred_at "
        "FROM audit_log a LEFT JOIN users u ON u.id = a.actor_user_id "
        "WHERE ($1 = '' OR a.entity_type = $1) "
        "  AND ($2 = '' OR a.entity_id = $2) "
        "  AND ($3 = '' OR a.id < NULLIF($3, '')::bigint) "
        "  AND (CASE $4::int WHEN 4 THEN TRUE "
        "        WHEN 3 THEN u.department_id = NULLIF($5, '')::int "
        "        ELSE a.actor_user_id = $6::uuid END) "
        "ORDER BY a.id DESC LIMIT $7::int",
        entityType, entityId, beforeId, std::to_string(static_cast<int>(scope)),
        ctx->departmentId ? std::to_string(*ctx->departmentId) : std::string(), ctx->userId,
        std::to_string(limit));

    Json::Value data(Json::arrayValue);
    for (const auto &row : rows) {
        Json::Value a;
        a["id"] = row["id"].as<std::string>();
        a["action"] = row["action"].as<std::string>();
        a["entity_type"] = row["entity_type"].as<std::string>();
        a["entity_id"] = row["entity_id"].isNull() ? Json::Value()
                                                   : Json::Value(row["entity_id"].as<std::string>());
        a["actor"]["id"] = row["actor_user_id"].isNull()
                               ? Json::Value()
                               : Json::Value(row["actor_user_id"].as<std::string>());
        a["actor"]["name"] = row["actor_name"].isNull()
                                 ? Json::Value()
                                 : Json::Value(row["actor_name"].as<std::string>());
        a["before"] = row["before_data"].isNull() ? Json::Value()
                                                  : parseJson(row["before_data"].as<std::string>());
        a["after"] = row["after_data"].isNull() ? Json::Value()
                                                : parseJson(row["after_data"].as<std::string>());
        a["ip"] = row["ip"].isNull() ? Json::Value() : Json::Value(row["ip"].as<std::string>());
        a["occurred_at"] = row["occurred_at"].as<std::string>();
        data.append(a);
    }
    Json::Value out;
    out["data"] = data;
    out["next_before_id"] = data.empty() || static_cast<int>(data.size()) < limit
                                ? Json::Value()
                                : data[data.size() - 1]["id"];
    co_return jsonResponse(out);
}

}  // namespace erp::http
