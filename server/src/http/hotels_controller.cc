#include "http/hotels_controller.h"

#include "core/pricing.h"
#include "core/validation.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/pricing_queries.h"
#include "http/records.h"

namespace erp::http {
namespace {

namespace pricing = core::pricing;
using core::Scope;

std::string text(const Json::Value &v) { return v.isString() ? v.asString() : std::string(); }

drogon::Task<Json::Value> fetchHotel(const drogon::orm::DbClientPtr &db, const std::string &id) {
    const auto rows = co_await db->execSqlCoro(hotelSelect() + " AND h.id = $1::uuid", id);
    if (rows.empty()) {
        throw ApiError::notFound("Hotel");
    }
    co_return firstJson(rows);
}

Json::Value blocksFor(const UserContext &ctx, const drogon::orm::Result &rows) {
    Json::Value list = allJson(rows);
    if (!seesCost(ctx)) {
        for (auto &b : list) stripBlockCost(b);
    }
    return list;
}

// Blocks are contracted for events that are open for business, at active hotels, and the
// stay must make sense: at least one night, released no later than check-in.
drogon::Task<> checkBlock(const drogon::orm::DbClientPtr &db, const Json::Value &merged, bool referencesChanged) {
    if (pricing::nightsBetween(text(merged["check_in"]), text(merged["check_out"])) < 1) {
        throw ApiError::badRequest("invalid_dates", "Check-out must be after check-in");
    }
    if (const std::string release = text(merged["release_date"]);
        !release.empty() && release > text(merged["check_in"])) {
        throw ApiError::badRequest("invalid_dates", "The release date must be on or before check-in");
    }
    if (!referencesChanged) co_return;
    const auto hotel = co_await db->execSqlCoro(
        "SELECT active FROM hotels WHERE id = $1::uuid", text(merged["hotel_id"]));
    if (hotel.empty() || !hotel[0]["active"].as<bool>()) {
        throw ApiError::badRequest("invalid_hotel", "Choose an active hotel");
    }
    const auto event = co_await db->execSqlCoro(
        "SELECT status FROM events WHERE id = $1::uuid", text(merged["event_id"]));
    if (event.empty() || event[0]["status"].as<std::string>() != "approved") {
        throw ApiError::badRequest("invalid_event", "Rooms can only be contracted for events that are open for sales");
    }
}

}  // namespace

// ---- Hotels ------------------------------------------------------------------------------

drogon::Task<drogon::HttpResponsePtr> HotelsController::listHotels(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("hotels.read");
    const std::string search = queryParam(req, "q");
    const std::string country = queryParam(req, "country");
    const bool activeOnly = queryParam(req, "active") == "1";
    // Hotels in the show's city come first when choosing one for an event.
    const std::string near = queryParam(req, "near_city");
    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        hotelSelect() +
            " AND ($1 = '' OR h.name ILIKE '%' || $1 || '%' OR h.city ILIKE '%' || $1 || '%') "
            " AND ($2 = '' OR h.country = upper($2)) "
            " AND (NOT $3::boolean OR h.active) "
            "ORDER BY h.active DESC, ($5 <> '' AND lower(h.city) = lower($5)) DESC, h.city, h.name LIMIT $4::int",
        search, country, std::string(activeOnly ? "true" : "false"), std::to_string(limitParam(req, 300)), near);
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> HotelsController::getHotel(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    ctx->require("hotels.read");
    requireUuid(id, "Hotel");
    auto db = drogon::app().getDbClient();
    Json::Value hotel = co_await fetchHotel(db, id);
    const auto blocks = co_await db->execSqlCoro(
        roomBlockSelect() + " AND b.hotel_id = $1::uuid ORDER BY b.check_in DESC, b.room_type", id);
    hotel["blocks"] = blocksFor(*ctx, blocks);
    co_return jsonResponse(hotel);
}

drogon::Task<drogon::HttpResponsePtr> HotelsController::createHotel(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("hotels.create");
    Json::Value values = normalizeOrThrow(requireJsonBody(req), pricing::hotelFields(), true);
    if (!values.isMember("active") || values["active"].isNull()) values["active"] = true;
    if (!values.isMember("is_demo") || values["is_demo"].isNull()) values["is_demo"] = false;
    values["owner_id"] = ctx->userId;
    auto columns = columnsOf(pricing::hotelFields());
    columns.push_back("owner_id");

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const std::string id = co_await insertRecord(tx.get(), "hotels", columns, values);
    const Json::Value after = co_await fetchHotel(tx.get(), id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "hotel.create",
                                   .entityType = "hotel", .entityId = id, .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> HotelsController::updateHotel(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    ctx->require("hotels.write");
    requireUuid(id, "Hotel");
    Json::Value changes = normalizeOrThrow(requireJsonBody(req), pricing::hotelFields(), false);
    if (changes.isMember("active") && changes["active"].isNull()) changes["active"] = true;
    if (changes.isMember("is_demo") && changes["is_demo"].isNull()) changes["is_demo"] = false;

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await fetchHotel(tx.get(), id);
    co_await updateRecord(tx.get(), "hotels", id, columnsOf(pricing::hotelFields()), changes);
    const Json::Value after = co_await fetchHotel(tx.get(), id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "hotel.update",
                                   .entityType = "hotel", .entityId = id, .before = before,
                                   .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

// ---- Room blocks -------------------------------------------------------------------------

drogon::Task<drogon::HttpResponsePtr> HotelsController::listBlocks(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("hotels.read");
    const std::string eventId = queryParam(req, "event_id");
    const std::string hotelId = queryParam(req, "hotel_id");
    const std::string status = queryParam(req, "status");
    const bool upcoming = queryParam(req, "upcoming") == "1";
    // available=1: blocks that can still be sold from (not released, rooms left).
    const bool available = queryParam(req, "available") == "1";
    for (const auto *idParam : {&eventId, &hotelId}) {
        if (!idParam->empty() && !core::isUuid(*idParam)) {
            throw ApiError::badRequest("invalid_field", "Filter ids must be record ids");
        }
    }
    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        roomBlockSelect() +
            " AND ($1 = '' OR b.event_id = NULLIF($1, '')::uuid) "
            " AND ($2 = '' OR b.hotel_id = NULLIF($2, '')::uuid) "
            " AND ($3 = '' OR b.status = $3) "
            " AND (NOT $4::boolean OR b.check_out >= current_date) "
            " AND (NOT $5::boolean OR (b.status <> 'released' AND b.rooms > p.sold)) "
            "ORDER BY e.start_date, h.name, b.room_type LIMIT $6::int",
        eventId, hotelId, status, std::string(upcoming ? "true" : "false"),
        std::string(available ? "true" : "false"), std::to_string(limitParam(req, 300)));
    Json::Value body;
    body["data"] = blocksFor(*ctx, rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> HotelsController::getBlock(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    ctx->require("hotels.read");
    requireUuid(id, "Room block");
    Json::Value block = co_await fetchRoomBlock(drogon::app().getDbClient(), id);
    if (!seesCost(*ctx)) stripBlockCost(block);
    co_return jsonResponse(block);
}

drogon::Task<drogon::HttpResponsePtr> HotelsController::createBlock(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("hotels.create");
    Json::Value values = normalizeOrThrow(requireJsonBody(req), pricing::roomBlockFields(), true);
    if (!values.isMember("status") || values["status"].isNull()) values["status"] = "tentative";
    if (!values.isMember("attrition_pct") || values["attrition_pct"].isNull()) values["attrition_pct"] = 0;
    if (!values.isMember("breakfast") || values["breakfast"].isNull()) values["breakfast"] = false;
    values["owner_id"] = ctx->userId;

    auto db = drogon::app().getDbClient();
    co_await checkBlock(db, values, true);
    auto columns = columnsOf(pricing::roomBlockFields());
    columns.push_back("owner_id");
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const std::string id = co_await insertRecord(tx.get(), "room_blocks", columns, values);
    Json::Value after = co_await fetchRoomBlock(tx.get(), id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "room_block.create",
                                   .entityType = "room_block", .entityId = id, .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    if (!seesCost(*ctx)) stripBlockCost(after);
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> HotelsController::updateBlock(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    ctx->require("hotels.write");
    requireUuid(id, "Room block");
    Json::Value changes = normalizeOrThrow(requireJsonBody(req), pricing::roomBlockFields(), false);
    for (const char *key : {"status", "attrition_pct", "breakfast"}) {
        if (changes.isMember(key) && changes[key].isNull()) changes.removeMember(key);
    }

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM room_blocks WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchRoomBlock(tx.get(), id);
    Json::Value merged(Json::objectValue);
    merged["hotel_id"] = before["hotel"]["id"];
    merged["event_id"] = before["event"]["id"];
    for (const char *key : {"check_in", "check_out", "release_date"}) merged[key] = before[key];
    for (const auto &key : changes.getMemberNames()) merged[key] = changes[key];
    co_await checkBlock(tx.get(), merged, changes.isMember("hotel_id") || changes.isMember("event_id"));

    // Rooms already sold cannot be taken away, and a block that has sales stays where it is.
    const int sold = before["sold"].asInt();
    if (changes.isMember("rooms") && changes["rooms"].asInt() < sold) {
        throw ApiError(drogon::k409Conflict, "rooms_below_sold",
                       "This block already has " + std::to_string(sold) + " rooms sold");
    }
    const bool hasQuotes = !(co_await tx->execSqlCoro(
        "SELECT 1 FROM quote_lines WHERE room_block_id = $1::uuid LIMIT 1", id)).empty();
    if (hasQuotes) {
        const std::pair<const char *, Json::Value> fixed[] = {
            {"hotel_id", before["hotel"]["id"]}, {"event_id", before["event"]["id"]},
            {"check_in", before["check_in"]},    {"check_out", before["check_out"]},
            {"currency", before["currency"]}};
        for (const auto &[key, old] : fixed) {
            if (changes.isMember(key) && changes[key] != old) {
                throw ApiError(drogon::k409Conflict, "block_in_use",
                               "Quotes already use this block; its hotel, event, dates and currency are fixed");
            }
        }
    }

    co_await updateRecord(tx.get(), "room_blocks", id, columnsOf(pricing::roomBlockFields()), changes);
    Json::Value after = co_await fetchRoomBlock(tx.get(), id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId,
                                   .action = before["status"] != after["status"] ? "room_block.status" : "room_block.update",
                                   .entityType = "room_block", .entityId = id, .before = before,
                                   .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    if (!seesCost(*ctx)) stripBlockCost(after);
    co_return jsonResponse(after);
}

}  // namespace erp::http
