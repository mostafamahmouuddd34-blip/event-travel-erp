#include "http/bookings_controller.h"

#include "core/bookings.h"
#include "core/fields.h"
#include "core/validation.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/records.h"

#include <map>
#include <regex>

namespace erp::http {
namespace {

namespace bk = core::bookings;
using core::Scope;

std::string text(const Json::Value &v) {
    if (v.isString()) return v.asString();
    if (v.isIntegral()) return std::to_string(v.asInt64());
    return {};
}

ApiError conflict(const std::string &code, const std::string &message) {
    return {drogon::k409Conflict, code, message};
}

std::string person(const std::string &alias) {
    return "CASE WHEN " + alias + ".id IS NULL THEN NULL ELSE json_build_object('id', " + alias +
           ".id, 'full_name', " + alias + ".full_name) END";
}

// Who may see or change a booking: the deal owner's reach, as for quotes, or its assignee.
std::string bookingScopeSql() { return "(" + ownerScopeSql("o.owner_id") + " OR b.assignee_id = $1::uuid)"; }

// Rooms the hotel needs names for, the date it needs them by, and how far along they are.
const char *kRoomFacts =
    "  'rooms_total', COALESCE((SELECT sum(br.rooms) FROM booking_rooms br WHERE br.booking_id = b.id), 0), "
    "  'rooms_confirmed', COALESCE((SELECT sum(br.rooms) FROM booking_rooms br "
    "      WHERE br.booking_id = b.id AND br.confirmation_no IS NOT NULL), 0), "
    "  'rooms_named', (SELECT count(DISTINCT (g.booking_room_id, g.room_no)) FROM booking_guests g "
    "      JOIN booking_rooms br ON br.id = g.booking_room_id "
    "      WHERE g.booking_id = b.id AND g.room_no <= br.rooms), "
    "  'guest_count', (SELECT count(*) FROM booking_guests g WHERE g.booking_id = b.id), "
    "  'unassigned_count', (SELECT count(*) FROM booking_guests g "
    "      WHERE g.booking_id = b.id AND g.booking_room_id IS NULL), "
    "  'check_in', (SELECT min(rb.check_in) FROM booking_rooms br JOIN room_blocks rb ON rb.id = br.room_block_id "
    "      WHERE br.booking_id = b.id AND br.rooms > 0), "
    "  'check_out', (SELECT max(rb.check_out) FROM booking_rooms br JOIN room_blocks rb ON rb.id = br.room_block_id "
    "      WHERE br.booking_id = b.id AND br.rooms > 0), "
    "  'rooming_due', (SELECT min(COALESCE(rb.release_date, rb.check_in - 14)) FROM booking_rooms br "
    "      JOIN room_blocks rb ON rb.id = br.room_block_id WHERE br.booking_id = b.id AND br.rooms > 0), ";

std::string bookingSelect() {
    return std::string("SELECT json_build_object("
                       "  'id', b.id, 'number', b.number, 'status', b.status, 'notes', b.notes, "
                       "  'cancel_reason', b.cancel_reason, 'payment_status', b.payment_status, "
                       "  'amount_paid', b.amount_paid::text, 'guests_expected', b.guests_expected, "
                       "  'special_requests', b.special_requests, 'is_demo', b.is_demo, "
                       "  'started_at', iso_utc(b.started_at), 'confirmed_at', iso_utc(b.confirmed_at), 'cancelled_at', iso_utc(b.cancelled_at), "
                       "  'completed_at', iso_utc(b.completed_at), ") +
           kRoomFacts +
           "  'quote', json_build_object('id', q.id, 'number', q.number, 'version', q.version, "
           "     'total', q.total::text, 'currency', q.currency), "
           "  'lead', CASE WHEN ol.id IS NULL THEN NULL ELSE json_build_object("
           "     'id', ol.id, 'company_name', ol.company_name, 'contact_name', ol.contact_name) END, "
           "  'opportunity', json_build_object('id', o.id, 'title', o.title, 'owner_id', o.owner_id, "
           "     'company', json_build_object('id', oc.id, 'name', oc.name), "
           "     'contact', CASE WHEN oct.id IS NULL THEN NULL ELSE json_build_object("
           "                  'id', oct.id, 'full_name', oct.full_name, 'email', oct.email, 'phone', oct.phone) END, "
           "     'event', CASE WHEN oe.id IS NULL THEN NULL ELSE json_build_object("
           "                'id', oe.id, 'name', oe.name, 'start_date', oe.start_date, "
           "                'end_date', oe.end_date, 'city', oe.city, 'venue', oe.venue) END), "
           "  'owner', " + person("ou") + ", 'assignee', " + person("ba") + ", "
           "  'created_at', iso_utc(b.created_at), 'updated_at', iso_utc(b.updated_at) "
           ")::text "
           "FROM bookings b "
           "JOIN quotes q ON q.id = b.quote_id "
           "JOIN opportunities o ON o.id = b.opportunity_id "
           "JOIN companies oc ON oc.id = o.company_id "
           "LEFT JOIN contacts oct ON oct.id = o.contact_id "
           "LEFT JOIN events oe ON oe.id = o.event_id "
           "LEFT JOIN leads ol ON ol.id = o.lead_id "
           "JOIN users ou ON ou.id = o.owner_id "
           "LEFT JOIN users ba ON ba.id = b.assignee_id "
           "WHERE TRUE ";
}

const char *kRoomSelect =
    "SELECT json_build_object("
    "  'id', br.id, 'rooms', br.rooms, 'occupancy', br.occupancy, "
    "  'confirmation_no', br.confirmation_no, 'confirmed_at', iso_utc(br.confirmed_at), "
    "  'named_rooms', (SELECT count(DISTINCT g.room_no) FROM booking_guests g "
    "      WHERE g.booking_room_id = br.id AND g.room_no <= br.rooms), "
    "  'guest_count', (SELECT count(*) FROM booking_guests g WHERE g.booking_room_id = br.id), "
    "  'rooming_due', COALESCE(rb.release_date, rb.check_in - 14), "
    "  'room_block', json_build_object('id', rb.id, 'room_type', rb.room_type, "
    "     'check_in', rb.check_in, 'check_out', rb.check_out, 'release_date', rb.release_date, "
    "     'breakfast', rb.breakfast, 'cancellation_terms', rb.cancellation_terms, "
    "     'hotel', json_build_object('id', h.id, 'name', h.name, 'stars', h.stars, 'city', h.city, "
    "        'state', h.state, 'postal_code', h.postal_code, 'country', h.country, 'address', h.address, "
    "        'phone', h.phone, 'email', h.email, 'is_demo', h.is_demo)) "
    ")::text "
    "FROM booking_rooms br JOIN room_blocks rb ON rb.id = br.room_block_id JOIN hotels h ON h.id = rb.hotel_id "
    "WHERE br.booking_id = $1::uuid ORDER BY h.name, rb.room_type, br.created_at";

const char *kGuestSelect =
    "SELECT json_build_object("
    "  'id', g.id, 'full_name', g.full_name, 'email', g.email, 'phone', g.phone, "
    "  'nationality', g.nationality, 'booking_room_id', g.booking_room_id, 'room_no', g.room_no, "
    "  'arrival', g.arrival, 'departure', g.departure, 'requests', g.requests "
    ")::text "
    "FROM booking_guests g LEFT JOIN booking_rooms br ON br.id = g.booking_room_id "
    "LEFT JOIN room_blocks rb ON rb.id = br.room_block_id LEFT JOIN hotels h ON h.id = rb.hotel_id "
    "WHERE g.booking_id = $1::uuid "
    "ORDER BY g.booking_room_id IS NULL, h.name, rb.room_type, g.room_no, g.full_name, g.created_at";

void decorate(Json::Value &booking) { booking["label"] = bk::bookingLabel(booking["number"].asInt()); }

// The booking with its rooms and guests, within the caller's reach at `scope`.
drogon::Task<Json::Value> fetchBooking(const drogon::orm::DbClientPtr &db, const UserContext &ctx, Scope scope,
                                       const std::string &id) {
    const auto a = scopeArgs(ctx, scope);
    const auto rows = co_await db->execSqlCoro(bookingSelect() + " AND " + bookingScopeSql() + " AND b.id = $4::uuid",
                                               a.userId, a.departmentId, a.scope, id);
    if (rows.empty()) {
        throw ApiError::notFound("Booking");
    }
    Json::Value booking = firstJson(rows);
    decorate(booking);
    booking["rooms"] = allJson(co_await db->execSqlCoro(kRoomSelect, id));
    booking["guests"] = allJson(co_await db->execSqlCoro(kGuestSelect, id));
    co_return booking;
}

void requireAction(const Json::Value &booking, const std::string &action) {
    if (bk::checkBookingAction(booking["status"].asString(), action)) {
        if (action == "edit") {
            throw conflict("booking_locked", "A cancelled or completed booking cannot be changed");
        }
        throw conflict("invalid_status", "This booking cannot be " + action + "ed from its current status");
    }
}

// Locks the booking and loads it within the caller's reach for `permission`.
drogon::Task<Json::Value> lockForWrite(const drogon::orm::DbClientPtr &tx, const UserContext &ctx,
                                       const std::string &id, const std::string &permission = "bookings.write") {
    requireUuid(id, "Booking");
    const Scope scope = ctx.require(permission);
    co_await tx->execSqlCoro("SELECT 1 FROM bookings WHERE id = $1::uuid FOR UPDATE", id);
    co_return co_await fetchBooking(tx, ctx, scope, id);
}

drogon::Task<> audit(const drogon::orm::DbClientPtr &db, const UserContext &ctx, const drogon::HttpRequestPtr &req,
                     const std::string &action, const std::string &id, const Json::Value &before,
                     const Json::Value &after) {
    co_await writeAudit(db, {.actorUserId = ctx.userId, .action = action, .entityType = "booking", .entityId = id,
                             .before = before, .after = after, .ip = clientIp(req)});
}

std::vector<bk::RoomState> roomStates(const Json::Value &booking) {
    std::vector<bk::RoomState> states;
    for (const auto &r : booking["rooms"]) {
        states.push_back({.rooms = r["rooms"].asInt(), .namedRooms = r["named_rooms"].asInt(),
                          .confirmed = !r["confirmation_no"].isNull()});
    }
    return states;
}

// A confirmed booking that no longer meets the bar (a room unconfirmed, a room left without a
// name) goes back to processing, so the list never shows it as done when it is not.
drogon::Task<Json::Value> settle(const drogon::orm::DbClientPtr &tx, const UserContext &ctx, const std::string &id) {
    Json::Value after = co_await fetchBooking(tx, ctx, Scope::All, id);
    if (after["status"].asString() == "confirmed" && bk::confirmBlocker(roomStates(after))) {
        co_await tx->execSqlCoro(
            "UPDATE bookings SET status = 'processing', confirmed_at = NULL, updated_at = now() WHERE id = $1::uuid",
            id);
        after = co_await fetchBooking(tx, ctx, Scope::All, id);
    }
    co_return after;
}

const Json::Value *findRoom(const Json::Value &booking, const std::string &roomId) {
    for (const auto &r : booking["rooms"]) {
        if (r["id"].asString() == roomId) return &r;
    }
    return nullptr;
}

// Checks where a guest is put and fills in the room number when only the room set is given.
// `guestId` is the guest being moved, so they do not count against their own room.
drogon::Task<> placeGuest(const drogon::orm::DbClientPtr &tx, const Json::Value &booking, Json::Value &merged,
                          const std::string &guestId) {
    const std::string roomId = text(merged["booking_room_id"]);
    if (roomId.empty()) {
        if (!text(merged["room_no"]).empty()) {
            throw ApiError::badRequest("invalid_field", "Choose the hotel room set for this room number");
        }
        merged["room_no"] = Json::nullValue;
        // Without a room the dates can still be wrong way round.
        const std::string a = text(merged["arrival"]), d = text(merged["departure"]);
        if (!a.empty() && !d.empty() && d <= a) {
            throw ApiError::badRequest("invalid_dates", "Departure must be after arrival");
        }
        co_return;
    }
    const Json::Value *room = findRoom(booking, roomId);
    if (!room) {
        throw ApiError::badRequest("invalid_field", "That room is not part of this booking");
    }
    const auto &block = (*room)["room_block"];
    if (bk::checkStay(text(merged["arrival"]), text(merged["departure"]), block["check_in"].asString(),
                      block["check_out"].asString())) {
        throw ApiError::badRequest("invalid_dates", "The stay must be within the hotel dates, " +
                                                        block["check_in"].asString() + " to " +
                                                        block["check_out"].asString());
    }
    const int rooms = (*room)["rooms"].asInt();
    const int occupancy = (*room)["occupancy"].asInt();
    const auto taken = co_await tx->execSqlCoro(
        "SELECT room_no, count(*)::int AS n FROM booking_guests WHERE booking_room_id = $1::uuid "
        "AND ($2 = '' OR id <> $2::uuid) GROUP BY room_no",
        roomId, guestId);
    std::map<int, int> count;
    for (const auto &t : taken) count[t["room_no"].as<int>()] = t["n"].as<int>();

    if (text(merged["room_no"]).empty()) {
        for (int no = 1; no <= rooms; ++no) {
            if (count[no] < occupancy) {
                merged["room_no"] = no;
                co_return;
            }
        }
        throw conflict("room_full", "Every room in this set is full");
    }
    const int no = merged["room_no"].asInt();
    if (no > rooms) {
        throw ApiError::badRequest("invalid_field", "This booking has " + std::to_string(rooms) + " rooms here");
    }
    if (count[no] >= occupancy) {
        throw conflict("room_full", "Room " + std::to_string(no) + " already has " + std::to_string(occupancy) +
                                        (occupancy == 1 ? " guest" : " guests"));
    }
}

const std::vector<std::string> kGuestColumns = {"full_name", "email",     "phone",     "nationality", "booking_room_id",
                                                "room_no",   "arrival",   "departure", "requests"};

}  // namespace

// ---- Reading -----------------------------------------------------------------------------

drogon::Task<drogon::HttpResponsePtr> BookingsController::list(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto a = scopeArgs(*ctx, ctx->require("bookings.read"));
    const std::string status = queryParam(req, "status");
    const std::string eventId = queryParam(req, "event_id");
    const std::string search = queryParam(req, "q");
    const bool mine = queryParam(req, "assignee") == "me";
    const bool due = queryParam(req, "due") == "1";
    if (!eventId.empty() && !core::isUuid(eventId)) {
        throw ApiError::badRequest("invalid_field", "event_id must be an id");
    }
    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        bookingSelect() + " AND " + bookingScopeSql() +
            // 'open' is everything the booking team still has to finish.
            " AND ($4 = '' OR b.status = $4 OR ($4 = 'open' AND b.status IN ('pending', 'processing'))) "
            " AND ($5 = '' OR o.event_id = NULLIF($5, '')::uuid) "
            " AND ($6 = '' OR oc.name ILIKE '%' || $6 || '%' OR o.title ILIKE '%' || $6 || '%' "
            "      OR ('B-' || b.number) ILIKE '%' || $6 || '%' "
            "      OR EXISTS (SELECT 1 FROM booking_guests g WHERE g.booking_id = b.id "
            "                 AND g.full_name ILIKE '%' || $6 || '%')) "
            " AND (NOT $7::boolean OR b.assignee_id = $1::uuid) "
            // Due: still open and the hotel wants names within two weeks (or already late).
            " AND (NOT $8::boolean OR (b.status IN ('pending', 'processing') AND EXISTS ("
            "      SELECT 1 FROM booking_rooms br JOIN room_blocks rb ON rb.id = br.room_block_id "
            "      WHERE br.booking_id = b.id AND br.rooms > 0 "
            "        AND COALESCE(rb.release_date, rb.check_in - 14) <= current_date + 14))) "
            "ORDER BY CASE b.status WHEN 'pending' THEN 0 WHEN 'processing' THEN 1 WHEN 'confirmed' THEN 2 ELSE 3 END, "
            "  (SELECT min(COALESCE(rb.release_date, rb.check_in - 14)) FROM booking_rooms br "
            "   JOIN room_blocks rb ON rb.id = br.room_block_id WHERE br.booking_id = b.id AND br.rooms > 0) "
            "  NULLS LAST, b.number DESC "
            "LIMIT $9::int",
        a.userId, a.departmentId, a.scope, status, eventId, search, std::string(mine ? "true" : "false"),
        std::string(due ? "true" : "false"), std::to_string(limitParam(req, 200)));
    Json::Value list = allJson(rows);
    for (auto &b : list) decorate(b);
    Json::Value body;
    body["data"] = list;
    co_return jsonResponse(body);
}

// Sales creates the booking once the client has accepted the quote and paid at least a deposit.
// It starts as pending, holding the quote's rooms, until the booking team picks it up.
drogon::Task<drogon::HttpResponsePtr> BookingsController::create(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto a = scopeArgs(*ctx, ctx->require("bookings.create"));
    const Json::Value &body = requireJsonBody(req);
    const std::string quoteId = core::toLower(reqString(body, "quote_id"));
    requireUuid(quoteId, "Quote");
    Json::Value values = normalizeOrThrow(body, bk::bookingFields(), false);
    values.removeMember("assignee_id");
    std::optional<bool> isDemo;
    if (body.isMember("is_demo")) {
        if (!body["is_demo"].isBool()) {
            throw ApiError::badRequest("invalid_field", "is_demo must be true or false");
        }
        isDemo = body["is_demo"].asBool();
    }

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const auto quotes = co_await tx->execSqlCoro(
        "SELECT q.status, q.opportunity_id::text AS opportunity_id, "
        "       EXISTS (SELECT 1 FROM bookings bk WHERE bk.quote_id = q.id) AS booked "
        "FROM quotes q JOIN opportunities o ON o.id = q.opportunity_id "
        "WHERE q.id = $4::uuid AND " + ownerScopeSql("o.owner_id") + " FOR UPDATE OF q",
        a.userId, a.departmentId, a.scope, quoteId);
    if (quotes.empty()) {
        throw ApiError::notFound("Quote");
    }
    if (quotes[0]["booked"].as<bool>()) {
        throw conflict("booking_exists", "This quote already has a booking");
    }
    if (const auto problem = bk::checkCanCreateBooking(quotes[0]["status"].as<std::string>(),
                                                       text(values["payment_status"]), text(values["amount_paid"]))) {
        throw conflict(*problem, *problem == "quote_not_accepted"
                                     ? "Only a quote the client accepted can be booked"
                                     : "Record the client's payment (a deposit or full payment) first");
    }
    values["quote_id"] = quoteId;
    values["opportunity_id"] = quotes[0]["opportunity_id"].as<std::string>();
    values["created_by"] = ctx->userId;
    values["is_demo"] = isDemo.value_or(false);
    std::vector<std::string> columns = {"quote_id", "opportunity_id", "created_by", "is_demo"};
    for (const auto &c : columnsOf(bk::bookingFields())) {
        if (values.isMember(c) && c != "assignee_id") columns.push_back(c);
    }
    const std::string id = co_await insertRecord(tx.get(), "bookings", columns, values);
    co_await tx->execSqlCoro(
        "INSERT INTO booking_rooms (booking_id, room_block_id, rooms) "
        "SELECT $1::uuid, room_block_id, sum(quantity) FROM quote_lines "
        "WHERE quote_id = $2::uuid AND room_block_id IS NOT NULL GROUP BY room_block_id",
        id, quoteId);
    const Json::Value after = co_await fetchBooking(tx.get(), *ctx, Scope::All, id);
    co_await audit(tx.get(), *ctx, req, "booking.create", id, Json::Value(), after);
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> BookingsController::get(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("bookings.read");
    requireUuid(id, "Booking");
    auto db = drogon::app().getDbClient();
    co_return jsonResponse(co_await fetchBooking(db, *ctx, scope, id));
}

drogon::Task<drogon::HttpResponsePtr> BookingsController::roomingList(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("bookings.read");
    requireUuid(id, "Booking");
    const std::string roomId = queryParam(req, "room_id");
    auto db = drogon::app().getDbClient();
    const Json::Value booking = co_await fetchBooking(db, *ctx, scope, id);
    if (!roomId.empty() && !findRoom(booking, roomId)) {
        throw ApiError::notFound("Room");
    }

    std::map<std::string, const Json::Value *> rooms;
    for (const auto &r : booking["rooms"]) rooms[r["id"].asString()] = &r;
    // A byte-order mark so spreadsheet programs read Arabic names correctly.
    std::string csv = "\xEF\xBB\xBF";
    csv += "Hotel,Room type,Room,Guest,Email,Phone,Nationality,Arrival,Departure,Requests,Confirmation\r\n";
    for (const auto &g : booking["guests"]) {
        const std::string gRoom = text(g["booking_room_id"]);
        if (!roomId.empty() && gRoom != roomId) continue;
        const Json::Value *r = gRoom.empty() ? nullptr : rooms[gRoom];
        std::vector<std::string> cells;
        if (r) {
            const auto &block = (*r)["room_block"];
            cells = {block["hotel"]["name"].asString(), block["room_type"].asString(), text(g["room_no"]),
                     g["full_name"].asString(), text(g["email"]), text(g["phone"]), text(g["nationality"]),
                     g["arrival"].isNull() ? block["check_in"].asString() : g["arrival"].asString(),
                     g["departure"].isNull() ? block["check_out"].asString() : g["departure"].asString(),
                     text(g["requests"]), text((*r)["confirmation_no"])};
        } else {
            cells = {"", "", "", g["full_name"].asString(), text(g["email"]), text(g["phone"]),
                     text(g["nationality"]), text(g["arrival"]), text(g["departure"]), text(g["requests"]), ""};
        }
        for (std::size_t i = 0; i < cells.size(); ++i) {
            if (i) csv += ',';
            csv += bk::csvField(cells[i]);
        }
        csv += "\r\n";
    }
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setContentTypeString("text/csv; charset=utf-8");
    resp->addHeader("Content-Disposition",
                    "attachment; filename=\"rooming-list-" + booking["label"].asString() + ".csv\"");
    resp->addHeader("Cache-Control", "no-store");
    resp->setBody(std::move(csv));
    co_return resp;
}

// ---- Changing ----------------------------------------------------------------------------

drogon::Task<drogon::HttpResponsePtr> BookingsController::update(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    Json::Value changes = normalizeOrThrow(requireJsonBody(req), bk::bookingFields(), false);
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");
    if (changes.isMember("assignee_id") && text(changes["assignee_id"]) != text(before["assignee"]["id"])) {
        const Scope assign = ctx->require("bookings.assign");
        if (!changes["assignee_id"].isNull()) {
            co_await requireAssignable(tx.get(), *ctx, assign, changes["assignee_id"].asString(), "bookings.approve");
        }
    }
    // Payment status and amount are required columns: an empty value keeps the current one.
    for (const char *key : {"payment_status", "amount_paid"}) {
        if (changes.isMember(key) && changes[key].isNull()) changes.removeMember(key);
    }
    co_await updateRecord(tx.get(), "bookings", id, columnsOf(bk::bookingFields()), changes);
    const Json::Value after = co_await fetchBooking(tx.get(), *ctx, Scope::All, id);
    co_await audit(tx.get(), *ctx, req, "booking.update", id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> BookingsController::updateRoom(drogon::HttpRequestPtr req, std::string id,
                                                                     std::string roomId) {
    const auto ctx = co_await requireUser(req);
    requireUuid(roomId, "Room");
    Json::Value changes = normalizeOrThrow(requireJsonBody(req), bk::bookingRoomFields(), false);
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");
    const Json::Value *room = findRoom(before, roomId);
    if (!room) {
        throw ApiError::notFound("Room");
    }
    if (changes.isMember("rooms") && changes["rooms"].isNull()) changes.removeMember("rooms");
    if (changes.isMember("occupancy") && changes["occupancy"].isNull()) changes.removeMember("occupancy");

    if (changes.isMember("rooms")) {
        const int want = changes["rooms"].asInt();
        const int have = (*room)["rooms"].asInt();
        const auto used = co_await tx->execSqlCoro(
            "SELECT COALESCE(max(room_no), 0)::int AS n FROM booking_guests WHERE booking_room_id = $1::uuid", roomId);
        if (want < used[0]["n"].as<int>()) {
            throw conflict("rooms_in_use", "Move or remove the guests in room " + std::to_string(used[0]["n"].as<int>()) +
                                               " before giving rooms back");
        }
        if (want > have) {
            // Taking more rooms: the block must still have them.
            const auto avail = co_await tx->execSqlCoro(
                "SELECT rb.status, rb.rooms - block_rooms(rb.id, ARRAY['accepted']) AS available "
                "FROM room_blocks rb WHERE rb.id = $1::uuid FOR UPDATE",
                (*room)["room_block"]["id"].asString());
            const int available = avail[0]["available"].as<int>();
            if (avail[0]["status"].as<std::string>() == "released" || want - have > available) {
                throw conflict("not_enough_rooms", "Only " + std::to_string(available) + " more rooms are left in this block");
            }
        }
    }
    if (changes.isMember("occupancy")) {
        const auto most = co_await tx->execSqlCoro(
            "SELECT COALESCE(max(n), 0)::int AS n FROM (SELECT count(*) AS n FROM booking_guests "
            "WHERE booking_room_id = $1::uuid GROUP BY room_no) t",
            roomId);
        if (changes["occupancy"].asInt() < most[0]["n"].as<int>()) {
            throw conflict("room_full", "A room already has " + std::to_string(most[0]["n"].as<int>()) + " guests");
        }
    }
    std::vector<std::string> columns;
    for (const auto &c : columnsOf(bk::bookingRoomFields())) {
        if (changes.isMember(c)) columns.push_back(c);
    }
    co_await updateRecord(tx.get(), "booking_rooms", roomId, columns, changes);
    if (changes.isMember("confirmation_no")) {
        co_await tx->execSqlCoro(
            "UPDATE booking_rooms SET confirmed_at = CASE WHEN confirmation_no IS NULL THEN NULL "
            "  ELSE COALESCE(confirmed_at, now()) END WHERE id = $1::uuid",
            roomId);
    }
    co_await tx->execSqlCoro("UPDATE bookings SET updated_at = now() WHERE id = $1::uuid", id);
    const Json::Value after = co_await settle(tx.get(), *ctx, id);
    co_await audit(tx.get(), *ctx, req, "booking.room_update", id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> BookingsController::addGuest(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    Json::Value values = normalizeOrThrow(requireJsonBody(req), bk::guestFields(), true);
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");
    if (before["guests"].size() >= 2000) {
        throw conflict("too_many_guests", "A booking holds up to 2,000 guests");
    }
    co_await placeGuest(tx.get(), before, values, "");
    values["booking_id"] = id;
    auto columns = kGuestColumns;
    columns.push_back("booking_id");
    co_await insertRecord(tx.get(), "booking_guests", columns, values);
    co_await tx->execSqlCoro("UPDATE bookings SET updated_at = now() WHERE id = $1::uuid", id);
    const Json::Value after = co_await settle(tx.get(), *ctx, id);
    co_await audit(tx.get(), *ctx, req, "booking.guest_add", id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> BookingsController::importGuests(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Json::Value &body = requireJsonBody(req);
    const std::string pasted = reqString(body, "text");
    if (pasted.size() > 200'000) {
        throw ApiError::badRequest("invalid_field", "Paste up to 200 KB at a time");
    }
    auto rows = bk::splitPastedRows(pasted);
    // A header row copied with the names is skipped.
    static const std::regex header("^(name|full name|guest|guest name|الاسم|اسم الضيف)$", std::regex::icase);
    if (!rows.empty() && std::regex_match(rows[0][0], header)) rows.erase(rows.begin());
    if (rows.empty()) {
        throw ApiError::badRequest("invalid_field", "Paste at least one name");
    }
    if (rows.size() > 1000) {
        throw ApiError::badRequest("invalid_field", "Paste up to 1,000 guests at a time");
    }
    // Columns: name, email, phone, nationality. Each line is checked before anything is saved.
    std::vector<Json::Value> guests;
    static const char *names[] = {"full_name", "email", "phone", "nationality"};
    for (std::size_t i = 0; i < rows.size(); ++i) {
        Json::Value in(Json::objectValue);
        for (std::size_t c = 0; c < 4 && c < rows[i].size(); ++c) in[names[c]] = rows[i][c];
        auto out = core::normalizeFields(in, bk::guestFields(), true);
        if (out.error) {
            throw ApiError::badRequest("invalid_row",
                                       "Line " + std::to_string(i + 1) + ": " + out.error->message);
        }
        guests.push_back(out.values);
    }

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");
    if (before["guests"].size() + guests.size() > 2000) {
        throw conflict("too_many_guests", "A booking holds up to 2,000 guests");
    }
    const std::vector<std::string> columns = {"booking_id", "full_name", "email", "phone", "nationality"};
    for (auto &g : guests) {
        g["booking_id"] = id;
        co_await insertRecord(tx.get(), "booking_guests", columns, g);
    }
    co_await tx->execSqlCoro("UPDATE bookings SET updated_at = now() WHERE id = $1::uuid", id);
    const Json::Value after = co_await fetchBooking(tx.get(), *ctx, Scope::All, id);
    Json::Value summary;
    summary["imported"] = static_cast<Json::UInt64>(guests.size());
    co_await audit(tx.get(), *ctx, req, "booking.guest_import", id, summary, Json::nullValue);
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> BookingsController::updateGuest(drogon::HttpRequestPtr req, std::string id,
                                                                      std::string guestId) {
    const auto ctx = co_await requireUser(req);
    requireUuid(guestId, "Guest");
    const Json::Value changes = normalizeOrThrow(requireJsonBody(req), bk::guestFields(), false);
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");
    Json::Value merged;
    for (const auto &g : before["guests"]) {
        if (g["id"].asString() == guestId) merged = g;
    }
    if (merged.isNull()) {
        throw ApiError::notFound("Guest");
    }
    for (const auto &key : changes.getMemberNames()) merged[key] = changes[key];
    // Moving to another room set without a number picks the first free room there.
    if (changes.isMember("booking_room_id") && !changes.isMember("room_no")) merged["room_no"] = Json::nullValue;
    co_await placeGuest(tx.get(), before, merged, guestId);
    co_await updateRecord(tx.get(), "booking_guests", guestId, kGuestColumns, merged);
    co_await tx->execSqlCoro("UPDATE bookings SET updated_at = now() WHERE id = $1::uuid", id);
    const Json::Value after = co_await settle(tx.get(), *ctx, id);
    co_await audit(tx.get(), *ctx, req, "booking.guest_update", id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> BookingsController::deleteGuest(drogon::HttpRequestPtr req, std::string id,
                                                                      std::string guestId) {
    const auto ctx = co_await requireUser(req);
    requireUuid(guestId, "Guest");
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");
    const auto removed = co_await tx->execSqlCoro(
        "DELETE FROM booking_guests WHERE id = $1::uuid AND booking_id = $2::uuid RETURNING id", guestId, id);
    if (removed.empty()) {
        throw ApiError::notFound("Guest");
    }
    co_await tx->execSqlCoro("UPDATE bookings SET updated_at = now() WHERE id = $1::uuid", id);
    const Json::Value after = co_await settle(tx.get(), *ctx, id);
    co_await audit(tx.get(), *ctx, req, "booking.guest_remove", id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> BookingsController::action(drogon::HttpRequestPtr req, std::string id,
                                                                 std::string verb) {
    // start, confirm, reopen and complete move the booking along (bookings.approve); cancel needs
    // bookings.delete; assign seats guests without a room (bookings.write).
    static const std::map<std::string, std::string> verbs = {
        {"start", "bookings.approve"},    {"confirm", "bookings.approve"}, {"reopen", "bookings.approve"},
        {"complete", "bookings.approve"}, {"cancel", "bookings.delete"},   {"assign", "bookings.write"}};
    if (!verbs.contains(verb)) {
        throw ApiError::notFound("Action");
    }
    const auto ctx = co_await requireUser(req);
    const auto *bodyPtr = req->getJsonObject().get();
    const Json::Value body = bodyPtr && bodyPtr->isObject() ? *bodyPtr : Json::Value(Json::objectValue);
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id, verbs.at(verb));
    requireAction(before, verb == "assign" ? "edit" : verb);

    if (verb == "start") {
        // The booking team picks it up; whoever starts it runs it unless someone already does.
        co_await tx->execSqlCoro(
            "UPDATE bookings SET status = 'processing', started_at = now(), "
            "  assignee_id = COALESCE(assignee_id, $2::uuid), updated_at = now() WHERE id = $1::uuid",
            id, ctx->userId);
    } else if (verb == "confirm") {
        if (const auto blocker = bk::confirmBlocker(roomStates(before))) {
            throw conflict(*blocker, *blocker == "rooms_unconfirmed"
                                         ? "Record the hotel's confirmation number for every room first"
                                         : "Every room needs at least one guest name first");
        }
        co_await tx->execSqlCoro(
            "UPDATE bookings SET status = 'confirmed', confirmed_at = now(), updated_at = now() WHERE id = $1::uuid", id);
    } else if (verb == "reopen") {
        co_await tx->execSqlCoro(
            "UPDATE bookings SET status = 'processing', confirmed_at = NULL, updated_at = now() WHERE id = $1::uuid",
            id);
    } else if (verb == "complete") {
        const auto over = co_await tx->execSqlCoro(
            "SELECT COALESCE(max(rb.check_out) <= current_date, TRUE) AS over FROM booking_rooms br "
            "JOIN room_blocks rb ON rb.id = br.room_block_id WHERE br.booking_id = $1::uuid AND br.rooms > 0",
            id);
        if (!over[0]["over"].as<bool>()) {
            throw conflict("stay_not_over", "A booking is completed after the guests check out");
        }
        co_await tx->execSqlCoro(
            "UPDATE bookings SET status = 'completed', completed_at = now(), updated_at = now() WHERE id = $1::uuid",
            id);
    } else if (verb == "cancel") {
        const std::string reason = core::trim(reqString(body, "reason"));
        if (reason.empty() || reason.size() > 1000) {
            throw ApiError::badRequest("reason_required", "Say why the booking is cancelled");
        }
        // The rooms go back to the blocks: sold rooms count only bookings that are not cancelled.
        co_await tx->execSqlCoro(
            "UPDATE bookings SET status = 'cancelled', cancel_reason = $2, cancelled_at = now(), "
            "updated_at = now() WHERE id = $1::uuid",
            id, reason);
    } else if (verb == "assign") {
        // Seats every guest without a room, in the order they were added.
        std::vector<bk::RoomFill> fills;
        std::vector<std::string> roomIds;
        for (const auto &r : before["rooms"]) {
            bk::RoomFill fill{.rooms = r["rooms"].asInt(), .occupancy = r["occupancy"].asInt(), .taken = {}};
            fill.taken.assign(static_cast<std::size_t>(fill.rooms), 0);
            for (const auto &g : before["guests"]) {
                if (g["booking_room_id"].asString() == r["id"].asString()) {
                    const int no = g["room_no"].asInt();
                    if (no >= 1 && no <= fill.rooms) ++fill.taken[static_cast<std::size_t>(no - 1)];
                }
            }
            fills.push_back(std::move(fill));
            roomIds.push_back(r["id"].asString());
        }
        std::vector<std::string> waiting;
        for (const auto &g : before["guests"]) {
            if (g["booking_room_id"].isNull()) waiting.push_back(g["id"].asString());
        }
        // Guests are listed by name; seat them in the order they were added instead.
        if (!waiting.empty()) {
            const auto ordered = co_await tx->execSqlCoro(
                "SELECT id::text FROM booking_guests WHERE booking_id = $1::uuid AND booking_room_id IS NULL "
                "ORDER BY created_at, full_name",
                id);
            waiting.clear();
            for (const auto &row : ordered) waiting.push_back(row["id"].as<std::string>());
        }
        const auto seats = bk::planSeats(fills, waiting.size());
        for (std::size_t i = 0; i < seats.size(); ++i) {
            co_await tx->execSqlCoro(
                "UPDATE booking_guests SET booking_room_id = $2::uuid, room_no = $3::int, updated_at = now() "
                "WHERE id = $1::uuid",
                waiting[i], roomIds[seats[i].set], std::to_string(seats[i].roomNo));
        }
        co_await tx->execSqlCoro("UPDATE bookings SET updated_at = now() WHERE id = $1::uuid", id);
    }

    const Json::Value after = co_await fetchBooking(tx.get(), *ctx, Scope::All, id);
    co_await audit(tx.get(), *ctx, req, "booking." + verb, id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after);
}

}  // namespace erp::http
