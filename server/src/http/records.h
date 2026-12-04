#pragma once

// Shared building blocks for the business-record controllers (events, CRM, leads, pipeline,
// activities): scope-filtered reads, validated inserts and updates, and owner checks.

#include "core/fields.h"
#include "core/permissions.h"
#include "http/auth.h"

#include <drogon/HttpRequest.h>
#include <drogon/orm/DbClient.h>
#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <string>
#include <vector>

namespace erp::http {

// Validates a request body against a field list; throws ApiError 400 on the first problem.
Json::Value normalizeOrThrow(const Json::Value &body, const std::vector<core::FieldSpec> &specs,
                             bool creating);

// SQL that is true when the record owned by `ownerExpr` is within the caller's reach.
// Uses the placeholders $1 caller id, $2 caller department id ('' = none), $3 scope (1..4):
//   own: the caller owns it; team: the caller or someone reporting to them owns it;
//   department: the owner is in the caller's department; all: everything.
std::string ownerScopeSql(const std::string &ownerExpr);

// The three values for $1..$3 above.
struct ScopeArgs {
    std::string userId;
    std::string departmentId;
    std::string scope;
};
ScopeArgs scopeArgs(const UserContext &ctx, core::Scope scope);

// Column names of a field list, e.g. for INSERT and UPDATE.
std::vector<std::string> columnsOf(const std::vector<core::FieldSpec> &specs);

// INSERT INTO table (columns) from a JSON object of already validated values; returns the id.
drogon::Task<std::string> insertRecord(const drogon::orm::DbClientPtr &db, const std::string &table,
                                       const std::vector<std::string> &columns,
                                       const Json::Value &values);

// Updates the given columns of one row from a JSON object: keys present in `values` replace
// the column, absent keys keep the current value. Also bumps updated_at.
drogon::Task<> updateRecord(const drogon::orm::DbClientPtr &db, const std::string &table,
                            const std::string &id, const std::vector<std::string> &columns,
                            const Json::Value &values);

// The first column of the first row parsed as JSON (queries return one json_build_object).
Json::Value firstJson(const drogon::orm::Result &rows);
Json::Value allJson(const drogon::orm::Result &rows);

// Throws 400 unless `userId` is an active user who holds `permission` and is within the
// caller's reach at `scope` (the same team/department rule as the staff list).
drogon::Task<> requireAssignable(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                 core::Scope scope, const std::string &userId,
                                 const std::string &permission);

// A record id from the URL; anything that is not a UUID is simply "not found".
void requireUuid(const std::string &id, const std::string &what);

// Paging and search parameters shared by list endpoints.
std::string queryParam(const drogon::HttpRequestPtr &req, const std::string &name);
int limitParam(const drogon::HttpRequestPtr &req, int fallback = 100, int maximum = 500);

}  // namespace erp::http
