#pragma once

#include "core/permissions.h"
#include "http/auth.h"

#include <drogon/orm/DbClient.h>
#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <map>
#include <string>
#include <vector>

// Who may hand out which access. Shared by staff accounts (roles and extra permissions for one
// person) and the role editor.
//
// The rule: you may only grant access you hold yourself, at no wider reach. An administrator
// (roles.manage for everyone) may grant any permission and any role except Owner. Only an
// Owner may make someone an Owner, change the Owner role, or change an Owner's account.
namespace erp::http {

using Grants = std::map<std::string, core::Scope>;

// Reads {"bookings.read": "all", "leads.write": "own"} from `body[field]`. Throws 400
// invalid_field for a malformed key or reach. Keys are checked against the table separately.
Grants parseGrants(const Json::Value &body, const std::string &field);

// {"bookings.read": "all", ...} for responses and the audit trail.
Json::Value grantsJson(const Grants &grants);

// Throws 400 unknown_permission when a key is not in the permissions table.
drogon::Task<> checkKnownPermissions(const drogon::orm::DbClientPtr &db, const Grants &grants);

// Throws 403 cannot_grant when `ctx` may not hand out these permissions.
void checkCanGrantPermissions(const UserContext &ctx, const Grants &grants);

// Throws 400 unknown_role or 403 cannot_grant for the roles with these codes.
drogon::Task<> checkCanGrantRoles(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                  const std::vector<std::string> &codes);

// Whether the person holds the Owner role.
drogon::Task<bool> isOwner(const drogon::orm::DbClientPtr &db, const std::string &userId);

// Throws 403 owner_protected unless `ctx` is an Owner when `targetUserId` is one.
drogon::Task<> protectOwner(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                            const std::string &targetUserId);

// Role codes as a PostgreSQL text[] literal. Codes are already restricted to [a-z_].
std::string pgTextArray(const std::vector<std::string> &codes);

}  // namespace erp::http
