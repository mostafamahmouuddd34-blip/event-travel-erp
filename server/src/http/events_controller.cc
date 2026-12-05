#include "http/events_controller.h"

#include "core/sales.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/records.h"

namespace erp::http {
namespace {

using core::Scope;

// $1..$3 scope, $4 whether drafts are visible.
std::string eventSelect() {
    return "SELECT json_build_object("
           "  'id', e.id, 'name', e.name, 'industry', e.industry, 'city', e.city, "
           "  'country', e.country, 'venue', e.venue, 'start_date', e.start_date, "
           "  'end_date', e.end_date, 'website', e.website, 'organizer', e.organizer, "
           "  'expected_visitors', e.expected_visitors, "
           "  'expected_exhibitors', e.expected_exhibitors, 'status', e.status, 'notes', e.notes, "
           "  'owner', json_build_object('id', ou.id, 'full_name', ou.full_name), "
           "  'approved_by', CASE WHEN au.id IS NULL THEN NULL "
           "                 ELSE json_build_object('id', au.id, 'full_name', au.full_name) END, "
           "  'approved_at', iso_utc(e.approved_at), "
           "  'lead_count', (SELECT count(*) FROM leads l WHERE l.event_id = e.id), "
           "  'opportunity_count', (SELECT count(*) FROM opportunities o WHERE o.event_id = e.id), "
           "  'created_at', iso_utc(e.created_at), 'updated_at', iso_utc(e.updated_at) "
           ")::text "
           "FROM events e JOIN users ou ON ou.id = e.owner_id "
           "LEFT JOIN users au ON au.id = e.approved_by "
           "WHERE " + ownerScopeSql("e.owner_id") +
           "  AND ($4::boolean OR e.status <> 'draft') ";
}

const char *boolText(bool b) { return b ? "true" : "false"; }

drogon::Task<Json::Value> fetchEvent(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                     Scope scope, const std::string &id) {
    const auto a = scopeArgs(ctx, scope);
    const auto rows =
        co_await db->execSqlCoro(eventSelect() + " AND e.id = $5::uuid", a.userId, a.departmentId,
                                 a.scope, std::string(boolText(core::sales::seesDraftEvents(ctx.permissions))), id);
    if (rows.empty()) {
        throw ApiError::notFound("Event");
    }
    co_return firstJson(rows);
}

void checkDates(const Json::Value &merged) {
    if (!core::sales::eventDatesValid(merged["start_date"].asString(), merged["end_date"].asString())) {
        throw ApiError::badRequest("invalid_dates", "The event cannot end before it starts");
    }
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> EventsController::list(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("events.read");
    const auto a = scopeArgs(*ctx, scope);
    const std::string status = queryParam(req, "status");
    const std::string search = queryParam(req, "q");
    const bool upcoming = queryParam(req, "upcoming") == "1";

    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        eventSelect() +
            " AND ($5 = '' OR e.status = $5) "
            " AND ($6 = '' OR e.name ILIKE '%' || $6 || '%' OR e.city ILIKE '%' || $6 || '%' "
            "      OR e.industry ILIKE '%' || $6 || '%') "
            " AND (NOT $7::boolean OR e.end_date >= current_date) "
            "ORDER BY e.start_date, e.name LIMIT $8::int",
        a.userId, a.departmentId, a.scope,
        std::string(boolText(core::sales::seesDraftEvents(ctx->permissions))), status, search,
        std::string(boolText(upcoming)), std::to_string(limitParam(req, 200)));
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> EventsController::get(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("events.read");
    requireUuid(id, "Event");
    co_return jsonResponse(co_await fetchEvent(drogon::app().getDbClient(), *ctx, scope, id));
}

drogon::Task<drogon::HttpResponsePtr> EventsController::create(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("events.create");
    Json::Value values = normalizeOrThrow(requireJsonBody(req), core::sales::eventFields(), true);
    checkDates(values);
    values["owner_id"] = ctx->userId;
    values["status"] = "draft";

    auto columns = columnsOf(core::sales::eventFields());
    columns.insert(columns.end(), {"owner_id", "status"});

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const std::string id = co_await insertRecord(tx.get(), "events", columns, values);
    const Json::Value after = co_await fetchEvent(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "event.create",
                                   .entityType = "event", .entityId = id, .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> EventsController::update(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("events.write");
    requireUuid(id, "Event");
    const Json::Value changes = normalizeOrThrow(requireJsonBody(req), core::sales::eventFields(), false);

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM events WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchEvent(tx.get(), *ctx, scope, id);
    Json::Value merged = before;
    for (const auto &key : changes.getMemberNames()) {
        merged[key] = changes[key];
    }
    checkDates(merged);
    co_await updateRecord(tx.get(), "events", id, columnsOf(core::sales::eventFields()), changes);
    const Json::Value after = co_await fetchEvent(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "event.update",
                                   .entityType = "event", .entityId = id, .before = before,
                                   .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> EventsController::setStatus(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    requireUuid(id, "Event");
    const std::string status = reqString(requireJsonBody(req), "status");
    // Opening an event for sales (or taking it back to draft) is an approval decision;
    // archiving a finished or dropped event is ordinary calendar upkeep.
    Scope scope;
    if (status == "approved" || status == "draft") {
        scope = ctx->require("events.approve");
    } else if (status == "archived") {
        scope = ctx->require("events.write");
    } else {
        throw ApiError::badRequest("invalid_field", "status must be draft, approved or archived");
    }

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM events WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchEvent(tx.get(), *ctx, scope, id);
    co_await tx->execSqlCoro(
        "UPDATE events SET status = $2, "
        "  approved_by = CASE WHEN $2 = 'approved' THEN $3::uuid "
        "                     WHEN $2 = 'draft' THEN NULL ELSE approved_by END, "
        "  approved_at = CASE WHEN $2 = 'approved' THEN now() "
        "                     WHEN $2 = 'draft' THEN NULL ELSE approved_at END, "
        "  updated_at = now() WHERE id = $1::uuid",
        id, status, ctx->userId);
    const Json::Value after = co_await fetchEvent(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "event." + status,
                                   .entityType = "event", .entityId = id, .before = before,
                                   .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

}  // namespace erp::http
