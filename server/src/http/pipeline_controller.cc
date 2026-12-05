#include "http/pipeline_controller.h"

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

std::string text(const Json::Value &v) { return v.isString() ? v.asString() : std::string(); }

// The deal must point at a company the caller can see, a contact of that company, and an
// event that is open for business (or any event, for people who maintain the calendar).
drogon::Task<> checkReferences(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                               const Json::Value &merged) {
    const Scope crm = ctx.permissions.scopeFor("crm.read");
    if (crm == Scope::None) {
        throw ApiError::forbidden("crm.read");
    }
    const std::string companyId = text(merged["company_id"]);
    co_await fetchCompany(db, ctx, crm, companyId);
    if (const std::string contactId = text(merged["contact_id"]); !contactId.empty()) {
        const auto rows = co_await db->execSqlCoro(
            "SELECT 1 FROM contacts WHERE id = $1::uuid AND company_id = $2::uuid", contactId, companyId);
        if (rows.empty()) {
            throw ApiError::badRequest("invalid_contact", "The contact does not work at this company");
        }
    }
    if (const std::string eventId = text(merged["event_id"]); !eventId.empty()) {
        const auto rows = co_await db->execSqlCoro(
            "SELECT status FROM events WHERE id = $1::uuid", eventId);
        if (rows.empty() || (rows[0]["status"].as<std::string>() == "draft" &&
                             !core::sales::seesDraftEvents(ctx.permissions))) {
            throw ApiError::badRequest("invalid_event", "Choose an event that is open for sales");
        }
    }
}

void checkStage(const Json::Value &merged) {
    if (auto rule = core::sales::checkStageChange(text(merged["stage"]), !merged["lost_reason"].isNull())) {
        if (*rule == "reason_required") {
            throw ApiError::badRequest(*rule, "Give a reason when marking a deal as lost");
        }
        throw ApiError::badRequest(*rule, "Unknown stage");
    }
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> PipelineController::list(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto a = scopeArgs(*ctx, ctx->require("pipeline.read"));
    const std::string stage = queryParam(req, "stage");
    const std::string owner = queryParam(req, "owner");
    const std::string companyId = queryParam(req, "company_id");
    const std::string eventId = queryParam(req, "event_id");
    const std::string search = queryParam(req, "q");
    const bool openOnly = queryParam(req, "open") == "1";
    for (const auto *idParam : {&companyId, &eventId}) {
        if (!idParam->empty() && !core::isUuid(*idParam)) {
            throw ApiError::badRequest("invalid_field", "Filter ids must be record ids");
        }
    }

    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        opportunitySelect() + " AND " + ownerScopeSql("o.owner_id") +
            " AND ($4 = '' OR o.stage = $4) "
            " AND ($5 = '' OR ($5 = 'me' AND o.owner_id = $1::uuid) OR o.owner_id::text = $5) "
            " AND ($6 = '' OR o.company_id = NULLIF($6, '')::uuid) "
            " AND ($7 = '' OR o.event_id = NULLIF($7, '')::uuid) "
            " AND ($8 = '' OR o.title ILIKE '%' || $8 || '%' OR oc.name ILIKE '%' || $8 || '%') "
            " AND (NOT $9::boolean OR o.stage NOT IN ('won', 'lost')) "
            "ORDER BY o.expected_close NULLS LAST, o.created_at DESC LIMIT $10::int",
        a.userId, a.departmentId, a.scope, stage, owner, companyId, eventId, search,
        std::string(openOnly ? "true" : "false"), std::to_string(limitParam(req, 300)));
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> PipelineController::get(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("pipeline.read");
    requireUuid(id, "Opportunity");
    co_return jsonResponse(co_await fetchOpportunity(drogon::app().getDbClient(), *ctx, scope, id));
}

drogon::Task<drogon::HttpResponsePtr> PipelineController::create(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("pipeline.create");
    const auto &body = requireJsonBody(req);
    Json::Value values = normalizeOrThrow(body, core::sales::opportunityFields(), true);
    if (!values.isMember("stage") || values["stage"].isNull()) values["stage"] = "prospecting";
    if (!values.isMember("currency") || values["currency"].isNull()) values["currency"] = "USD";
    if (!values.isMember("estimated_value") || values["estimated_value"].isNull()) values["estimated_value"] = "0.00";
    if (!values.isMember("lost_reason")) values["lost_reason"] = Json::Value();
    checkStage(values);

    auto db = drogon::app().getDbClient();
    co_await checkReferences(db, *ctx, values);
    std::string owner = ctx->userId;
    if (auto requested = optString(body, "owner_id"); requested && !requested->empty() &&
                                                      core::toLower(*requested) != ctx->userId) {
        owner = core::toLower(*requested);
        co_await requireAssignable(db, *ctx, scope, owner, "pipeline.write");
    }
    values["owner_id"] = owner;
    // 'now' is PostgreSQL's own input for the current time, so the database clock is used.
    values["closed_at"] = core::sales::isClosedStage(values["stage"].asString()) ? Json::Value("now") : Json::Value();
    auto columns = columnsOf(core::sales::opportunityFields());
    columns.insert(columns.end(), {"owner_id", "closed_at"});

    auto tx = TxGuard(co_await db->newTransactionCoro());
    const std::string id = co_await insertRecord(tx.get(), "opportunities", columns, values);
    const Json::Value after = co_await fetchOpportunity(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "opportunity.create",
                                   .entityType = "opportunity", .entityId = id, .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> PipelineController::update(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("pipeline.write");
    requireUuid(id, "Opportunity");
    const auto &body = requireJsonBody(req);
    Json::Value changes = normalizeOrThrow(body, core::sales::opportunityFields(), false);

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM opportunities WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchOpportunity(tx.get(), *ctx, scope, id);

    // The record as it will be, in the flat shape the rules check.
    Json::Value merged(Json::objectValue);
    merged["stage"] = before["stage"];
    merged["lost_reason"] = before["lost_reason"];
    merged["company_id"] = before["company"]["id"];
    merged["contact_id"] = before["contact"].isNull() ? Json::Value() : before["contact"]["id"];
    merged["event_id"] = before["event"].isNull() ? Json::Value() : before["event"]["id"];
    for (const auto &key : changes.getMemberNames()) {
        merged[key] = changes[key];
    }
    const std::string stage = merged["stage"].asString();
    if (stage != "lost") {
        merged["lost_reason"] = Json::Value();
        changes["lost_reason"] = Json::Value();  // reopening or winning clears the loss reason
    }
    checkStage(merged);
    if (changes.isMember("company_id") || changes.isMember("contact_id") || changes.isMember("event_id")) {
        co_await checkReferences(tx.get(), *ctx, merged);
    }
    if (auto requested = optString(body, "owner_id"); requested && !requested->empty() &&
                                                      core::toLower(*requested) != before["owner"]["id"].asString()) {
        co_await requireAssignable(tx.get(), *ctx, scope, core::toLower(*requested), "pipeline.write");
        changes["owner_id"] = core::toLower(*requested);
    }

    // closed_at follows the stage: set when a deal is won or lost, cleared when it reopens,
    // kept when the stage does not change. ('now' is PostgreSQL's input for the current time.)
    if (stage != before["stage"].asString()) {
        changes["closed_at"] = core::sales::isClosedStage(stage) ? Json::Value("now") : Json::Value();
    }
    auto columns = columnsOf(core::sales::opportunityFields());
    columns.insert(columns.end(), {"owner_id", "closed_at"});
    co_await updateRecord(tx.get(), "opportunities", id, columns, changes);
    const Json::Value after = co_await fetchOpportunity(tx.get(), *ctx, Scope::All, id);
    const std::string action = before["stage"] != after["stage"] ? "opportunity.stage" : "opportunity.update";
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = action,
                                   .entityType = "opportunity", .entityId = id, .before = before,
                                   .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> PipelineController::summary(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto a = scopeArgs(*ctx, ctx->require("pipeline.read"));
    const std::string owner = queryParam(req, "owner");
    auto db = drogon::app().getDbClient();
    // Values are summed per currency; deals are never converted between currencies here.
    const auto rows = co_await db->execSqlCoro(
        "SELECT o.stage, o.currency, count(*)::int AS n, sum(o.estimated_value)::text AS total "
        "FROM opportunities o WHERE " + ownerScopeSql("o.owner_id") +
            " AND ($4 = '' OR ($4 = 'me' AND o.owner_id = $1::uuid) OR o.owner_id::text = $4) "
            " AND (o.stage NOT IN ('won', 'lost') OR o.closed_at >= date_trunc('month', now()) - interval '2 months') "
            "GROUP BY o.stage, o.currency",
        a.userId, a.departmentId, a.scope, owner);

    Json::Value stages(Json::objectValue);
    for (const auto &stage : core::sales::opportunityStages()) {
        Json::Value s;
        s["count"] = 0;
        s["totals"] = Json::Value(Json::objectValue);
        s["probability"] = core::sales::stageProbability(stage);
        stages[stage] = s;
    }
    for (const auto &row : rows) {
        auto &s = stages[row["stage"].as<std::string>()];
        s["count"] = s["count"].asInt() + row["n"].as<int>();
        s["totals"][row["currency"].as<std::string>()] = row["total"].as<std::string>();
    }
    Json::Value body;
    body["stages"] = stages;
    body["closed_window"] = "this month and the two before";
    co_return jsonResponse(body);
}

}  // namespace erp::http
