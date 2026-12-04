#include "http/records.h"

#include "core/validation.h"
#include "http/api.h"

#include <drogon/HttpAppFramework.h>

#include <algorithm>
#include <cctype>

namespace erp::http {

Json::Value normalizeOrThrow(const Json::Value &body, const std::vector<core::FieldSpec> &specs,
                             bool creating) {
    auto result = core::normalizeFields(body, specs, creating);
    if (result.error) {
        throw ApiError::badRequest(result.error->code, result.error->message);
    }
    return result.values;
}

std::string ownerScopeSql(const std::string &o) {
    return "(CASE $3::int "
           "  WHEN 4 THEN TRUE "
           "  WHEN 3 THEN (" + o + " = $1::uuid OR EXISTS (SELECT 1 FROM users su WHERE su.id = " +
           o + " AND su.department_id = NULLIF($2, '')::int)) "
           "  WHEN 2 THEN (" + o + " = $1::uuid OR EXISTS (SELECT 1 FROM users su WHERE su.id = " +
           o + " AND su.manager_id = $1::uuid)) "
           "  ELSE " + o + " = $1::uuid END)";
}

ScopeArgs scopeArgs(const UserContext &ctx, core::Scope scope) {
    return {ctx.userId, ctx.departmentId ? std::to_string(*ctx.departmentId) : std::string(),
            std::to_string(static_cast<int>(scope))};
}

std::vector<std::string> columnsOf(const std::vector<core::FieldSpec> &specs) {
    std::vector<std::string> out;
    out.reserve(specs.size());
    for (const auto &spec : specs) {
        out.push_back(spec.name);
    }
    return out;
}

namespace {

std::string join(const std::vector<std::string> &columns, const std::string &prefix) {
    std::string out;
    for (size_t i = 0; i < columns.size(); ++i) {
        out += (i ? ", " : "") + prefix + columns[i];
    }
    return out;
}

}  // namespace

drogon::Task<std::string> insertRecord(const drogon::orm::DbClientPtr &db, const std::string &table,
                                       const std::vector<std::string> &columns,
                                       const Json::Value &values) {
    // jsonb_populate_record maps JSON keys to typed columns; table and column names come from
    // code, never from the request, and all values travel as one bound parameter.
    const std::string cols = join(columns, "");
    const auto rows = co_await db->execSqlCoro(
        "INSERT INTO " + table + " (" + cols + ") SELECT " + join(columns, "r.") +
            " FROM jsonb_populate_record(NULL::" + table + ", $1::jsonb) r RETURNING id",
        toJsonString(values));
    co_return rows[0]["id"].as<std::string>();
}

drogon::Task<> updateRecord(const drogon::orm::DbClientPtr &db, const std::string &table,
                            const std::string &id, const std::vector<std::string> &columns,
                            const Json::Value &values) {
    std::vector<std::string> present;
    for (const auto &c : columns) {
        if (values.isMember(c)) {
            present.push_back(c);
        }
    }
    if (present.empty()) {
        co_return;
    }
    // Populating on top of the current row keeps every column the request did not mention.
    co_await db->execSqlCoro("UPDATE " + table + " t SET (" + join(present, "") +
                                 ", updated_at) = (SELECT " + join(present, "r.") +
                                 ", now() FROM jsonb_populate_record(t, $2::jsonb) r) "
                                 "WHERE t.id = $1::uuid",
                             id, toJsonString(values));
}

Json::Value firstJson(const drogon::orm::Result &rows) {
    if (rows.empty()) {
        return Json::Value(Json::nullValue);
    }
    return parseJson(rows[0][0].as<std::string>());
}

Json::Value allJson(const drogon::orm::Result &rows) {
    Json::Value out(Json::arrayValue);
    for (const auto &row : rows) {
        out.append(parseJson(row[0].as<std::string>()));
    }
    return out;
}

drogon::Task<> requireAssignable(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                 core::Scope scope, const std::string &userId,
                                 const std::string &permission) {
    if (!core::isUuid(userId)) {
        throw ApiError::badRequest("invalid_field", "owner_id must be a user id");
    }
    const auto args = scopeArgs(ctx, scope);
    const auto rows = co_await db->execSqlCoro(
        "SELECT 1 FROM users u "
        "WHERE u.id = $4::uuid AND u.is_active "
        "  AND (CASE $3::int WHEN 4 THEN TRUE "
        "         WHEN 3 THEN (u.department_id = NULLIF($2, '')::int OR u.id = $1::uuid) "
        "         WHEN 2 THEN (u.manager_id = $1::uuid OR u.id = $1::uuid) "
        "         ELSE u.id = $1::uuid END) "
        "  AND EXISTS (SELECT 1 FROM user_roles ur JOIN role_permissions rp ON rp.role_id = ur.role_id "
        "              WHERE ur.user_id = u.id AND rp.permission_key = $5)",
        args.userId, args.departmentId, args.scope, userId, permission);
    if (rows.empty()) {
        throw ApiError::badRequest("invalid_owner",
                                   "That person cannot take this record, or is outside your team");
    }
}

void requireUuid(const std::string &id, const std::string &what) {
    if (!core::isUuid(id)) {
        throw ApiError::notFound(what);
    }
}

std::string queryParam(const drogon::HttpRequestPtr &req, const std::string &name) {
    return core::trim(req->getParameter(name));
}

int limitParam(const drogon::HttpRequestPtr &req, int fallback, int maximum) {
    const std::string raw = req->getParameter("limit");
    if (raw.empty() || raw.size() > 6 ||
        !std::all_of(raw.begin(), raw.end(), [](unsigned char c) { return std::isdigit(c); })) {
        return fallback;
    }
    return std::clamp(std::stoi(raw), 1, maximum);
}

}  // namespace erp::http
