#include "http/quotes_controller.h"

#include "core/pricing.h"
#include "core/sales.h"
#include "core/validation.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/pricing_queries.h"
#include "http/records.h"
#include "http/sales_queries.h"

namespace erp::http {
namespace {

namespace pricing = core::pricing;
using core::Scope;

std::string text(const Json::Value &v) { return v.isString() ? v.asString() : std::string(); }

ApiError conflict(const std::string &code, const std::string &message) {
    return {drogon::k409Conflict, code, message};
}

void requireAction(const Json::Value &quote, const std::string &action) {
    if (pricing::checkQuoteAction(quote["status"].asString(), action)) {
        if (action == "edit") {
            throw conflict("quote_locked", "Only a draft quote can be changed");
        }
        throw conflict("invalid_status", "This quote cannot be " + action + "ed from its current status");
    }
}

// Whether the caller's grant of `permission` reaches records owned by `ownerId`.
drogon::Task<bool> reaches(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                           const std::string &permission, const std::string &ownerId) {
    const Scope scope = ctx.permissions.scopeFor(permission);
    if (scope == Scope::None) co_return false;
    const auto a = scopeArgs(ctx, scope);
    const auto rows = co_await db->execSqlCoro(
        "SELECT 1 WHERE " + ownerScopeSql("$4::uuid"), a.userId, a.departmentId, a.scope, ownerId);
    co_return !rows.empty();
}

// Which of the quote's pending approvals the caller may give. Nobody approves their own quote.
struct MayApprove {
    bool discount = false;
    bool floor = false;
};

drogon::Task<MayApprove> mayApprove(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                    const Json::Value &quote) {
    MayApprove may;
    if (quote["owner"]["id"].asString() == ctx.userId) co_return may;
    const std::string dealOwner = quote["opportunity"]["owner_id"].asString();
    if (quote["needs_discount_approval"].asBool() && quote["discount_approved_by"].isNull()) {
        may.discount = co_await reaches(db, ctx, "pricing.discount.approve", dealOwner);
    }
    if (quote["needs_floor_approval"].asBool() && quote["floor_approved_by"].isNull()) {
        may.floor = co_await reaches(db, ctx, "pricing.floor.approve", dealOwner);
    }
    co_return may;
}

drogon::Task<Json::Value> respond(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                  const std::string &id) {
    Json::Value quote = co_await fetchQuote(db, ctx, Scope::All, id);
    const auto may = co_await mayApprove(db, ctx, quote);
    quote["can_approve"] = may.discount || may.floor;
    decorateQuote(quote, seesCost(ctx));
    co_return quote;
}

drogon::Task<> audit(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                     const drogon::HttpRequestPtr &req, const std::string &action,
                     const std::string &id, const Json::Value &before, const Json::Value &after) {
    co_await writeAudit(db, {.actorUserId = ctx.userId, .action = action, .entityType = "quote",
                             .entityId = id, .before = before, .after = after, .ip = clientIp(req)});
}

// Locks the quote and loads it within the caller's packages.write reach.
drogon::Task<Json::Value> lockForWrite(const drogon::orm::DbClientPtr &tx, const UserContext &ctx,
                                       const std::string &id) {
    requireUuid(id, "Quote");
    const Scope scope = ctx.require("packages.write");
    co_await tx->execSqlCoro("SELECT 1 FROM quotes WHERE id = $1::uuid FOR UPDATE", id);
    co_return co_await fetchQuote(tx, ctx, scope, id);
}

// A deal's event decides which rooms can be quoted and which price rule applies.
std::string eventOf(const Json::Value &quote) {
    const auto &event = quote["opportunity"]["event"];
    return event.isNull() ? std::string() : event["id"].asString();
}

drogon::Task<std::string> nextPosition(const drogon::orm::DbClientPtr &db, const std::string &quoteId) {
    const auto rows = co_await db->execSqlCoro(
        "SELECT (COALESCE(max(position), 0) + 1)::text AS p FROM quote_lines WHERE quote_id = $1::uuid", quoteId);
    co_return rows[0]["p"].as<std::string>();
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> QuotesController::list(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto a = scopeArgs(*ctx, ctx->require("packages.read"));
    const std::string status = queryParam(req, "status");
    const std::string oppId = queryParam(req, "opportunity_id");
    const std::string search = queryParam(req, "q");
    if (!oppId.empty() && !core::isUuid(oppId)) {
        throw ApiError::badRequest("invalid_field", "opportunity_id must be a record id");
    }
    // current=1 hides versions that were replaced.
    const bool current = queryParam(req, "current") == "1";
    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        quoteSelect() + " AND " + ownerScopeSql("o.owner_id") +
            " AND ($4 = '' OR q.status = $4) "
            " AND ($5 = '' OR q.opportunity_id = NULLIF($5, '')::uuid) "
            " AND ($6 = '' OR oc.name ILIKE '%' || $6 || '%' OR o.title ILIKE '%' || $6 || '%' "
            "      OR ('Q-' || q.number) ILIKE '%' || $6 || '%') "
            " AND (NOT $7::boolean OR q.status <> 'superseded') "
            "ORDER BY q.updated_at DESC LIMIT $8::int",
        a.userId, a.departmentId, a.scope, status, oppId, search,
        std::string(current ? "true" : "false"), std::to_string(limitParam(req, 200)));
    Json::Value list = allJson(rows);
    const bool withCost = seesCost(*ctx);
    for (auto &q : list) {
        const auto may = co_await mayApprove(db, *ctx, q);
        q["can_approve"] = may.discount || may.floor;
        decorateQuote(q, withCost);
    }
    Json::Value body;
    body["data"] = list;
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> QuotesController::get(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("packages.read");
    requireUuid(id, "Quote");
    auto db = drogon::app().getDbClient();
    co_await fetchQuote(db, *ctx, scope, id);  // reach check
    co_return jsonResponse(co_await respond(db, *ctx, id));
}

drogon::Task<drogon::HttpResponsePtr> QuotesController::create(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("packages.write");
    const auto &body = requireJsonBody(req);
    const std::string oppId = core::toLower(reqString(body, "opportunity_id"));
    requireUuid(oppId, "Opportunity");
    Json::Value values = normalizeOrThrow(body, pricing::quoteFields(), true);

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value deal = co_await fetchOpportunity(tx.get(), *ctx, scope, oppId);
    if (core::sales::isClosedStage(deal["stage"].asString())) {
        throw conflict("deal_closed", "This deal is closed; reopen it before quoting");
    }
    const std::string currency = text(values["currency"]).empty() ? deal["currency"].asString()
                                                                  : values["currency"].asString();
    const std::string discount = text(values["discount_pct"]).empty() ? "0.00" : values["discount_pct"].asString();
    if (percentBp(discount) > 10'000) {
        throw ApiError::badRequest("invalid_field", "The discount cannot be more than 100%");
    }
    const auto rows = co_await tx->execSqlCoro(
        "INSERT INTO quotes (number, opportunity_id, currency, valid_until, discount_pct, notes, owner_id) "
        "VALUES (nextval('quote_number_seq'), $1::uuid, $2, NULLIF($3, '')::date, $4::numeric, NULLIF($5, ''), $6::uuid) "
        "RETURNING id",
        oppId, currency, text(values["valid_until"]), discount, text(values["notes"]), ctx->userId);
    const std::string id = rows[0]["id"].as<std::string>();
    const Json::Value after = co_await respond(tx.get(), *ctx, id);
    co_await audit(tx.get(), *ctx, req, "quote.create", id, Json::Value(), after);
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> QuotesController::update(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    Json::Value changes = normalizeOrThrow(requireJsonBody(req), pricing::quoteFields(), false);
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");
    if (changes.isMember("currency")) {
        if (changes["currency"].isNull()) {
            changes.removeMember("currency");
        } else if (changes["currency"] != before["currency"] && before["lines"].size() > 0) {
            throw conflict("currency_locked", "Remove the lines before changing the quote currency");
        }
    }
    if (changes.isMember("discount_pct")) {
        if (changes["discount_pct"].isNull()) changes["discount_pct"] = "0.00";
        if (percentBp(changes["discount_pct"].asString()) > 10'000) {
            throw ApiError::badRequest("invalid_field", "The discount cannot be more than 100%");
        }
    }
    co_await updateRecord(tx.get(), "quotes", id, columnsOf(pricing::quoteFields()), changes);
    co_await recalcQuote(tx.get(), id);
    const Json::Value after = co_await respond(tx.get(), *ctx, id);
    co_await audit(tx.get(), *ctx, req, "quote.update", id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> QuotesController::addLine(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Json::Value values = normalizeOrThrow(requireJsonBody(req), pricing::quoteLineFields(), true);
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");

    const std::string kind = values["kind"].asString();
    const int quantity = values["quantity"].asInt();
    std::string description = text(values["description"]);
    std::string blockId;
    int nights = values["nights"].isInt() ? values["nights"].asInt() : 1;
    long long unitCost = 0;
    long long unitPrice = 0;
    const bool priceGiven = !text(values["unit_price"]).empty();
    if (priceGiven) unitPrice = *pricing::toCents(values["unit_price"].asString());

    if (kind == "room") {
        blockId = text(values["room_block_id"]);
        if (blockId.empty()) {
            throw ApiError::badRequest("missing_field", "room_block_id is required for rooms");
        }
        const std::string eventId = eventOf(before);
        if (eventId.empty()) {
            throw ApiError::badRequest("deal_has_no_event", "Link the deal to an event before quoting rooms");
        }
        co_await tx->execSqlCoro("SELECT 1 FROM room_blocks WHERE id = $1::uuid FOR UPDATE", blockId);
        const auto rows = co_await tx->execSqlCoro(
            "SELECT b.event_id::text AS event_id, b.status, b.rooms, b.check_out - b.check_in AS nights, "
            "  h.name || ' · ' || b.room_type AS label, "
            "  fx_convert(b.net_rate, b.currency, $2)::text AS cost, "
            "  block_rooms(b.id, ARRAY['accepted']) AS sold "
            "FROM room_blocks b JOIN hotels h ON h.id = b.hotel_id WHERE b.id = $1::uuid",
            blockId, before["currency"].asString());
        if (rows.empty() || rows[0]["event_id"].as<std::string>() != eventId) {
            throw ApiError::badRequest("invalid_block", "Choose a room block for this deal's event");
        }
        const auto &b = rows[0];
        if (b["status"].as<std::string>() == "released") {
            throw ApiError::badRequest("invalid_block", "These rooms were released to the hotel");
        }
        if (b["cost"].isNull()) {
            throw ApiError::badRequest("fx_missing", "There is no exchange rate for this block's currency yet");
        }
        const int available = b["rooms"].as<int>() - b["sold"].as<int>();
        if (quantity > available) {
            throw conflict("not_enough_rooms", "Only " + std::to_string(available) + " rooms are left in this block");
        }
        if (!values["nights"].isInt()) nights = b["nights"].as<int>();
        if (description.empty()) description = b["label"].as<std::string>();
        unitCost = *pricing::toCents(b["cost"].as<std::string>());
        if (!priceGiven) {
            const auto rule = co_await ruleForEvent(tx.get(), eventId);
            unitPrice = pricing::listPrice(unitCost, rule.markupBp);
        }
    } else {
        if (description.empty()) {
            throw ApiError::badRequest("missing_field", "description is required");
        }
        if (!priceGiven) {
            throw ApiError::badRequest("missing_field", "unit_price is required");
        }
        if (text(values["unit_cost"]).empty()) {
            throw ApiError::badRequest("missing_field", "unit_cost is required: what the service costs the agency");
        }
        unitCost = *pricing::toCents(values["unit_cost"].asString());
    }

    co_await tx->execSqlCoro(
        "INSERT INTO quote_lines (quote_id, position, kind, room_block_id, description, quantity, "
        "nights, unit_cost, unit_price) VALUES ($1::uuid, $2::int, $3, NULLIF($4, '')::uuid, $5, "
        "$6::int, $7::int, $8::numeric, $9::numeric)",
        id, co_await nextPosition(tx.get(), id), kind, blockId, description, std::to_string(quantity),
        std::to_string(nights), pricing::fromCents(unitCost), pricing::fromCents(unitPrice));
    co_await recalcQuote(tx.get(), id);
    const Json::Value after = co_await respond(tx.get(), *ctx, id);
    co_await audit(tx.get(), *ctx, req, "quote.line_add", id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> QuotesController::updateLine(drogon::HttpRequestPtr req, std::string id,
                                                                   std::string lineId) {
    const auto ctx = co_await requireUser(req);
    requireUuid(lineId, "Quote line");
    const auto &body = requireJsonBody(req);
    // The same fields as adding, all optional; kind and block stay as they are.
    std::vector<core::FieldSpec> specs;
    for (auto spec : pricing::quoteLineFields()) {
        if (spec.name == "kind" || spec.name == "room_block_id") continue;
        spec.required = false;
        specs.push_back(spec);
    }
    const Json::Value changes = normalizeOrThrow(body, specs, false);

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");
    const auto rows = co_await tx->execSqlCoro(
        "SELECT kind, room_block_id::text AS block, quantity FROM quote_lines "
        "WHERE id = $1::uuid AND quote_id = $2::uuid",
        lineId, id);
    if (rows.empty()) {
        throw ApiError::notFound("Quote line");
    }
    const bool room = rows[0]["kind"].as<std::string>() == "room";
    for (const char *key : {"quantity", "nights", "unit_price", "description"}) {
        if (changes.isMember(key) && changes[key].isNull()) {
            throw ApiError::badRequest("missing_field", std::string(key) + " cannot be empty");
        }
    }
    if (changes.isMember("unit_cost") && (room || changes["unit_cost"].isNull())) {
        throw ApiError::badRequest("invalid_field", room ? "Room cost comes from the block" : "unit_cost cannot be empty");
    }
    if (room && changes.isMember("quantity")) {
        const std::string blockId = rows[0]["block"].as<std::string>();
        co_await tx->execSqlCoro("SELECT 1 FROM room_blocks WHERE id = $1::uuid FOR UPDATE", blockId);
        const auto b = co_await tx->execSqlCoro(
            "SELECT rooms - block_rooms(id, ARRAY['accepted']) AS available FROM room_blocks WHERE id = $1::uuid",
            blockId);
        const int available = b[0]["available"].as<int>();
        if (changes["quantity"].asInt() > available) {
            throw conflict("not_enough_rooms", "Only " + std::to_string(available) + " rooms are left in this block");
        }
    }
    co_await tx->execSqlCoro(
        "UPDATE quote_lines SET "
        "  quantity = COALESCE(NULLIF($3, '')::int, quantity), "
        "  nights = COALESCE(NULLIF($4, '')::int, nights), "
        "  unit_price = COALESCE(NULLIF($5, '')::numeric, unit_price), "
        "  unit_cost = COALESCE(NULLIF($6, '')::numeric, unit_cost), "
        "  description = COALESCE(NULLIF($7, ''), description) "
        "WHERE id = $1::uuid AND quote_id = $2::uuid",
        lineId, id,
        changes["quantity"].isInt() ? std::to_string(changes["quantity"].asInt()) : std::string(),
        changes["nights"].isInt() ? std::to_string(changes["nights"].asInt()) : std::string(),
        text(changes["unit_price"]), text(changes["unit_cost"]), text(changes["description"]));
    co_await recalcQuote(tx.get(), id);
    const Json::Value after = co_await respond(tx.get(), *ctx, id);
    co_await audit(tx.get(), *ctx, req, "quote.line_update", id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> QuotesController::deleteLine(drogon::HttpRequestPtr req, std::string id,
                                                                   std::string lineId) {
    const auto ctx = co_await requireUser(req);
    requireUuid(lineId, "Quote line");
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const Json::Value before = co_await lockForWrite(tx.get(), *ctx, id);
    requireAction(before, "edit");
    const auto removed = co_await tx->execSqlCoro(
        "DELETE FROM quote_lines WHERE id = $1::uuid AND quote_id = $2::uuid RETURNING id", lineId, id);
    if (removed.empty()) {
        throw ApiError::notFound("Quote line");
    }
    co_await recalcQuote(tx.get(), id);
    const Json::Value after = co_await respond(tx.get(), *ctx, id);
    co_await audit(tx.get(), *ctx, req, "quote.line_delete", id, before, after);
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> QuotesController::action(drogon::HttpRequestPtr req, std::string id,
                                                               std::string verb) {
    static const std::set<std::string> verbs = {"submit", "reopen", "approve", "reject",
                                                "send",   "accept", "decline", "revise"};
    if (!verbs.contains(verb)) {
        throw ApiError::notFound("Action");
    }
    const auto ctx = co_await requireUser(req);
    requireUuid(id, "Quote");
    const auto *bodyPtr = req->getJsonObject().get();
    const Json::Value body = bodyPtr && bodyPtr->isObject() ? *bodyPtr : Json::Value(Json::objectValue);

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM quotes WHERE id = $1::uuid FOR UPDATE", id);

    Json::Value before;
    if (verb == "approve" || verb == "reject") {
        // Approvers need only to see the quote, not to be able to edit it.
        before = co_await fetchQuote(tx.get(), *ctx, ctx->require("packages.read"), id);
    } else {
        before = co_await fetchQuote(tx.get(), *ctx, ctx->require("packages.write"), id);
    }
    requireAction(before, verb);
    std::string resultId = id;
    std::string auditAction = "quote." + verb;

    if (verb == "submit") {
        if (before["lines"].empty()) {
            throw ApiError::badRequest("quote_empty", "Add at least one line before submitting");
        }
        const auto rule = co_await ruleForEvent(tx.get(), eventOf(before));
        std::vector<pricing::Line> lines;
        for (const auto &l : before["lines"]) {
            lines.push_back({.quantity = l["quantity"].asInt(), .nights = l["nights"].asInt(),
                             .unitCostCents = *pricing::toCents(l["unit_cost"].asString()),
                             .unitPriceCents = *pricing::toCents(l["unit_price"].asString())});
        }
        const int discountBp = percentBp(before["discount_pct"].asString());
        const auto needs = pricing::approvalsNeeded(pricing::computeTotals(lines, discountBp), discountBp, rule);
        co_await tx->execSqlCoro(
            "UPDATE quotes SET status = $2, needs_discount_approval = $3::boolean, "
            "  needs_floor_approval = $4::boolean, discount_approved_by = NULL, floor_approved_by = NULL, "
            "  floor_pct = $5::numeric, discount_limit_pct = $6::numeric, review_note = NULL, "
            "  submitted_at = now(), approved_at = CASE WHEN $2 = 'approved' THEN now() END, "
            "  updated_at = now() WHERE id = $1::uuid",
            id, std::string(needs.any() ? "pending_approval" : "approved"),
            std::string(needs.discount ? "true" : "false"), std::string(needs.floor ? "true" : "false"),
            pricing::fromCents(rule.floorBp), pricing::fromCents(rule.discountLimitBp));
    } else if (verb == "reopen") {
        co_await tx->execSqlCoro(
            "UPDATE quotes SET status = 'draft', needs_discount_approval = FALSE, "
            "  needs_floor_approval = FALSE, discount_approved_by = NULL, floor_approved_by = NULL, "
            "  floor_pct = NULL, discount_limit_pct = NULL, approved_at = NULL, updated_at = now() "
            "WHERE id = $1::uuid",
            id);
    } else if (verb == "approve" || verb == "reject") {
        const auto may = co_await mayApprove(tx.get(), *ctx, before);
        if (!may.discount && !may.floor) {
            if (before["owner"]["id"].asString() == ctx->userId) {
                throw ApiError(drogon::k403Forbidden, "self_approval", "You cannot approve your own quote");
            }
            throw ApiError(drogon::k403Forbidden, "forbidden", "You cannot approve what this quote is waiting for");
        }
        if (verb == "reject") {
            const std::string note = core::trim(reqString(body, "reason"));
            if (note.empty() || note.size() > 1000) {
                throw ApiError::badRequest("reason_required", "Say why the quote is sent back");
            }
            co_await tx->execSqlCoro(
                "UPDATE quotes SET status = 'draft', review_note = $2, needs_discount_approval = FALSE, "
                "  needs_floor_approval = FALSE, discount_approved_by = NULL, floor_approved_by = NULL, "
                "  floor_pct = NULL, discount_limit_pct = NULL, updated_at = now() WHERE id = $1::uuid",
                id, note);
        } else {
            // Each approver signs off what they may; the quote is approved when nothing is left.
            co_await tx->execSqlCoro(
                "UPDATE quotes SET "
                "  discount_approved_by = CASE WHEN $2::boolean THEN $4::uuid ELSE discount_approved_by END, "
                "  floor_approved_by = CASE WHEN $3::boolean THEN $4::uuid ELSE floor_approved_by END, "
                "  updated_at = now() WHERE id = $1::uuid",
                id, std::string(may.discount ? "true" : "false"), std::string(may.floor ? "true" : "false"),
                ctx->userId);
            co_await tx->execSqlCoro(
                "UPDATE quotes SET status = 'approved', approved_at = now() WHERE id = $1::uuid "
                "AND (NOT needs_discount_approval OR discount_approved_by IS NOT NULL) "
                "AND (NOT needs_floor_approval OR floor_approved_by IS NOT NULL)",
                id);
        }
    } else if (verb == "send") {
        co_await tx->execSqlCoro(
            "UPDATE quotes SET status = 'sent', sent_at = now(), updated_at = now() WHERE id = $1::uuid", id);
        // A deal with a proposal out is at least at the proposal stage.
        co_await tx->execSqlCoro(
            "UPDATE opportunities SET stage = 'proposal', updated_at = now() "
            "WHERE id = $1::uuid AND stage = 'prospecting'",
            before["opportunity"]["id"].asString());
    } else if (verb == "accept") {
        // Rooms must still be there: other quotes may have been accepted since this one was sent.
        const auto shortages = co_await tx->execSqlCoro(
            "WITH want AS (SELECT room_block_id AS b, sum(quantity) AS n FROM quote_lines "
            "              WHERE quote_id = $1::uuid AND room_block_id IS NOT NULL GROUP BY room_block_id), "
            "locked AS (SELECT rb.id FROM room_blocks rb JOIN want ON want.b = rb.id FOR UPDATE OF rb) "
            "SELECT h.name || ' · ' || rb.room_type AS label, "
            "       rb.rooms - block_rooms(rb.id, ARRAY['accepted']) AS available, want.n AS wanted, rb.status "
            "FROM want JOIN room_blocks rb ON rb.id = want.b JOIN hotels h ON h.id = rb.hotel_id "
            "WHERE rb.status = 'released' OR want.n > rb.rooms - block_rooms(rb.id, ARRAY['accepted'])",
            id);
        if (!shortages.empty()) {
            const auto &s = shortages[0];
            throw conflict("not_enough_rooms",
                           s["label"].as<std::string>() + ": only " + s["available"].as<std::string>() +
                               " rooms left");
        }
        const std::string oppId = before["opportunity"]["id"].asString();
        co_await tx->execSqlCoro(
            "UPDATE quotes SET status = 'superseded', updated_at = now() WHERE opportunity_id = $1::uuid "
            "AND id <> $2::uuid AND status IN ('draft', 'pending_approval', 'approved', 'sent')",
            oppId, id);
        co_await tx->execSqlCoro(
            "UPDATE quotes SET status = 'accepted', decided_at = now(), updated_at = now() WHERE id = $1::uuid", id);
        // Operations take over from here: a booking holds the rooms from now on.
        const auto booking = co_await tx->execSqlCoro(
            "INSERT INTO bookings (quote_id, opportunity_id, created_by) VALUES ($1::uuid, $2::uuid, $3::uuid) "
            "RETURNING id",
            id, oppId, ctx->userId);
        co_await tx->execSqlCoro(
            "INSERT INTO booking_rooms (booking_id, room_block_id, rooms) "
            "SELECT $1::uuid, room_block_id, sum(quantity) FROM quote_lines "
            "WHERE quote_id = $2::uuid AND room_block_id IS NOT NULL GROUP BY room_block_id",
            booking[0]["id"].as<std::string>(), id);
        co_await tx->execSqlCoro(
            "UPDATE opportunities SET stage = 'won', lost_reason = NULL, closed_at = now(), "
            "  estimated_value = $2::numeric, currency = $3, updated_at = now() "
            "WHERE id = $1::uuid",
            oppId, before["total"].asString(), before["currency"].asString());
    } else if (verb == "decline") {
        const std::string reason = core::trim(reqString(body, "reason"));
        if (reason.empty() || reason.size() > 1000) {
            throw ApiError::badRequest("reason_required", "Say why the client declined");
        }
        co_await tx->execSqlCoro(
            "UPDATE quotes SET status = 'declined', decline_reason = $2, decided_at = now(), "
            "updated_at = now() WHERE id = $1::uuid",
            id, reason);
    } else if (verb == "revise") {
        if (core::sales::isClosedStage(before["opportunity"]["stage"].asString())) {
            throw conflict("deal_closed", "This deal is closed; reopen it before quoting");
        }
        const auto rows = co_await tx->execSqlCoro(
            "INSERT INTO quotes (number, version, opportunity_id, currency, valid_until, discount_pct, "
            "  notes, owner_id) "
            "SELECT q.number, (SELECT max(version) + 1 FROM quotes WHERE number = q.number), "
            "  q.opportunity_id, q.currency, q.valid_until, q.discount_pct, q.notes, $2::uuid "
            "FROM quotes q WHERE q.id = $1::uuid RETURNING id",
            id, ctx->userId);
        resultId = rows[0]["id"].as<std::string>();
        // Lines keep the cost locked when the original was made.
        co_await tx->execSqlCoro(
            "INSERT INTO quote_lines (quote_id, position, kind, room_block_id, description, quantity, "
            "  nights, unit_cost, unit_price) "
            "SELECT $2::uuid, position, kind, room_block_id, description, quantity, nights, unit_cost, "
            "  unit_price FROM quote_lines WHERE quote_id = $1::uuid",
            id, resultId);
        co_await recalcQuote(tx.get(), resultId);
        co_await tx->execSqlCoro(
            "UPDATE quotes SET status = 'superseded', updated_at = now() WHERE id = $1::uuid AND status = 'sent'", id);
    }

    const Json::Value after = co_await respond(tx.get(), *ctx, resultId);
    if (verb == "approve" && after["status"].asString() != "approved") auditAction = "quote.approve_partial";
    co_await audit(tx.get(), *ctx, req, auditAction, resultId, before, after);
    co_await tx.commit();
    co_return jsonResponse(after, verb == "revise" ? drogon::k201Created : drogon::k200OK);
}

}  // namespace erp::http
