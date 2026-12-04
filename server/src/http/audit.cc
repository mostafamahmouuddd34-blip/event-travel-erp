#include "http/audit.h"

#include "http/api.h"

namespace erp::http {

drogon::Task<> writeAudit(const drogon::orm::DbClientPtr &db, const AuditEntry &entry) {
    co_await db->execSqlCoro(
        "INSERT INTO audit_log (actor_user_id, action, entity_type, entity_id, before_data, "
        "after_data, ip) VALUES (NULLIF($1, '')::uuid, $2, $3, NULLIF($4, ''), "
        "NULLIF($5, 'null')::jsonb, NULLIF($6, 'null')::jsonb, $7)",
        entry.actorUserId.value_or(""), entry.action, entry.entityType,
        entry.entityId.value_or(""), toJsonString(entry.before), toJsonString(entry.after),
        entry.ip);
}

}  // namespace erp::http
