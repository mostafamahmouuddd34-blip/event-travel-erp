#include "http/activities_controller.h"

#include "core/sales.h"
#include "core/validation.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/records.h"
#include "http/sales_queries.h"

namespace erp::http {
namespace {

using core::Scope;

struct ParentRule {
    std::string readPermission;
    std::string writePermission;
};

ParentRule ruleFor(const std::string &entityType) {
    if (entityType == "lead") return {"leads.read", "leads.write"};
    if (entityType == "company") return {"crm.read", "crm.write"};
    if (entityType == "opportunity") return {"pipeline.read", "pipeline.write"};
    throw ApiError::badRequest("invalid_field", "entity_type must be lead, company or opportunity");
}

// Throws 403/404 unless the caller may read (or write) the record the activity belongs to.
// Returns the scope the caller holds for it.
drogon::Task<Scope> requireParent(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                  const std::string &entityType, const std::string &entityId,
                                  bool write) {
    const ParentRule rule = ruleFor(entityType);
    const Scope scope = ctx.require(write ? rule.writePermission : rule.readPermission);
    if (!core::isUuid(entityId)) {
        throw ApiError::notFound("Record");
    }
    if (entityType == "lead") {
        co_await fetchLead(db, ctx, scope, entityId);
    } else if (entityType == "company") {
        co_await fetchCompany(db, ctx, scope, entityId);
    } else {
        co_await fetchOpportunity(db, ctx, scope, entityId);
    }
    co_return scope;
}

drogon::Task<Json::Value> fetchActivity(const drogon::orm::DbClientPtr &db, const std::string &id) {
    const auto rows = co_await db->execSqlCoro(activitySelect() + " AND a.id = $1::uuid", id);
    if (rows.empty()) {
        throw ApiError::notFound("Activity");
    }
    co_return firstJson(rows);
}

const std::vector<std::string> kColumns = {"kind", "subject", "body", "due_at", "owner_id", "done_at"};

// Turns the API's "done": true/false into the stored done_at timestamp.
void applyDone(Json::Value &values) {
    if (values.isMember("done")) {
        values["done_at"] = values["done"].asBool() ? Json::Value("now") : Json::Value();
        values.removeMember("done");
    }
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> ActivitiesController::list(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const std::string entityType = queryParam(req, "entity_type");
    const std::string entityId = core::toLower(queryParam(req, "entity_id"));
    auto db = drogon::app().getDbClient();
    co_await requireParent(db, *ctx, entityType, entityId, false);
    // Open tasks first (soonest due), then everything else, newest first.
    const auto rows = co_await db->execSqlCoro(
        activitySelect() + " AND a.entity_type = $1 AND a.entity_id = $2::uuid "
                           "ORDER BY (a.kind = 'task' AND a.done_at IS NULL) DESC, "
                           "  CASE WHEN a.kind = 'task' AND a.done_at IS NULL THEN a.due_at END NULLS LAST, "
                           "  a.created_at DESC LIMIT 500",
        entityType, entityId);
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> ActivitiesController::myTasks(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        activitySelect() + " AND a.owner_id = $1::uuid AND a.kind = 'task' AND a.done_at IS NULL "
                           "ORDER BY a.due_at NULLS LAST, a.created_at LIMIT $2::int",
        ctx->userId, std::to_string(limitParam(req, 50, 200)));
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> ActivitiesController::create(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto &body = requireJsonBody(req);
    const std::string entityType = reqString(body, "entity_type");
    const std::string entityId = core::toLower(reqString(body, "entity_id"));
    Json::Value values = normalizeOrThrow(body, core::sales::activityFields(), true);

    auto db = drogon::app().getDbClient();
    const Scope scope = co_await requireParent(db, *ctx, entityType, entityId, true);
    std::string owner = ctx->userId;
    if (values.isMember("owner_id") && !values["owner_id"].isNull() && values["owner_id"].asString() != ctx->userId) {
        owner = values["owner_id"].asString();
        co_await requireAssignable(db, *ctx, scope, owner, ruleFor(entityType).writePermission);
    }
    values["owner_id"] = owner;
    // A logged call, email, meeting or note already happened; a task is open until done.
    const bool isTask = values["kind"].asString() == "task";
    if (!values.isMember("done")) {
        values["done"] = !isTask;
    }
    applyDone(values);
    values["entity_type"] = entityType;
    values["entity_id"] = entityId;
    values["created_by"] = ctx->userId;
    auto columns = kColumns;
    columns.insert(columns.end(), {"entity_type", "entity_id", "created_by"});

    auto tx = TxGuard(co_await db->newTransactionCoro());
    const std::string id = co_await insertRecord(tx.get(), "activities", columns, values);
    const Json::Value after = co_await fetchActivity(tx.get(), id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "activity.create",
                                   .entityType = entityType, .entityId = entityId, .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> ActivitiesController::update(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    requireUuid(id, "Activity");
    Json::Value changes = normalizeOrThrow(requireJsonBody(req), core::sales::activityFields(), false);
    changes.removeMember("kind");  // what happened does not change kind afterwards

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM activities WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchActivity(tx.get(), id);
    const std::string entityType = before["entity_type"].asString();
    const std::string entityId = before["entity_id"].asString();
    // The person doing the task, or who wrote it, may update it if they can still see the
    // record; anyone else needs write access to the record.
    const bool mine = before["owner"]["id"].asString() == ctx->userId ||
                      before["created_by"]["id"].asString() == ctx->userId;
    const Scope scope = co_await requireParent(tx.get(), *ctx, entityType, entityId, !mine);
    if (changes.isMember("owner_id")) {
        if (changes["owner_id"].isNull()) {
            changes.removeMember("owner_id");
        } else if (changes["owner_id"].asString() != before["owner"]["id"].asString()) {
            const Scope writeScope = ctx->permissions.scopeFor(ruleFor(entityType).writePermission);
            if (writeScope == Scope::None) {
                throw ApiError::forbidden(ruleFor(entityType).writePermission);
            }
            co_await requireAssignable(tx.get(), *ctx, std::min(scope, writeScope),
                                       changes["owner_id"].asString(), ruleFor(entityType).writePermission);
        }
    }
    applyDone(changes);
    co_await updateRecord(tx.get(), "activities", id, kColumns, changes);
    const Json::Value after = co_await fetchActivity(tx.get(), id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "activity.update",
                                   .entityType = entityType, .entityId = entityId,
                                   .before = before, .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

}  // namespace erp::http
