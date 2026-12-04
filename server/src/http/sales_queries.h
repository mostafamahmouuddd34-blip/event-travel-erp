#pragma once

// Read queries shared by the CRM, leads, pipeline, activity and dashboard controllers. Each
// SELECT returns one JSON text column per row and ends in "WHERE TRUE", so callers append
// their own conditions (normally the scope rule from records.h, with $1..$3).

#include "core/permissions.h"
#include "http/auth.h"

#include <drogon/orm/DbClient.h>
#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <string>

namespace erp::http {

std::string companySelect();      // alias c
std::string contactSelect();      // alias ct, joined to its company as c
std::string opportunitySelect();  // alias o
std::string leadSelect();         // alias l
std::string activitySelect();     // alias a

// Leads add two rules to the owner scope: you always see leads you created, and anyone with
// team scope or wider sees the unassigned pool (so managers can hand it out).
std::string leadScopeSql();

drogon::Task<Json::Value> fetchCompany(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                       core::Scope scope, const std::string &id);
drogon::Task<Json::Value> fetchLead(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                    core::Scope scope, const std::string &id);
drogon::Task<Json::Value> fetchOpportunity(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                           core::Scope scope, const std::string &id);

}  // namespace erp::http
