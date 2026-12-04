#pragma once

#include <drogon/orm/DbClient.h>
#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <optional>
#include <string>

namespace erp::http {

struct AuditEntry {
    std::optional<std::string> actorUserId;
    std::string action;      // e.g. "user.create", "auth.login"
    std::string entityType;  // e.g. "user"
    std::optional<std::string> entityId;
    Json::Value before = Json::nullValue;
    Json::Value after = Json::nullValue;
    std::string ip;
};

// Appends to the audit trail. Pass the open transaction so the record commits
// (or rolls back) together with the change it describes.
drogon::Task<> writeAudit(const drogon::orm::DbClientPtr &db, const AuditEntry &entry);

}  // namespace erp::http
