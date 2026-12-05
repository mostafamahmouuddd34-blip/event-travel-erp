#include "http/pricing_queries.h"

#include "http/api.h"
#include "http/records.h"

namespace erp::http {

namespace pricing = core::pricing;

namespace {
std::string person(const std::string &alias) {
    return "CASE WHEN " + alias + ".id IS NULL THEN NULL ELSE json_build_object('id', " + alias +
           ".id, 'full_name', " + alias + ".full_name) END";
}

long long cents(const Json::Value &v) {
    if (!v.isString()) return 0;
    return pricing::toCents(v.asString()).value_or(0);
}
}  // namespace

int percentBp(const std::string &percent) {
    return static_cast<int>(pricing::toCents(percent).value_or(0));
}

std::string hotelSelect() {
    return "SELECT json_build_object("
           "  'id', h.id, 'name', h.name, 'city', h.city, 'country', h.country, "
           "  'address', h.address, 'state', h.state, 'postal_code', h.postal_code, 'is_demo', h.is_demo, "
           "  'stars', h.stars, 'website', h.website, 'phone', h.phone, "
           "  'email', h.email, 'contact_name', h.contact_name, 'notes', h.notes, "
           "  'active', h.active, 'owner', " + person("hu") + ", "
           "  'block_count', (SELECT count(*) FROM room_blocks b WHERE b.hotel_id = h.id), "
           "  'upcoming_rooms', (SELECT COALESCE(sum(b.rooms), 0) FROM room_blocks b "
           "                     WHERE b.hotel_id = h.id AND b.status <> 'released' "
           "                       AND b.check_out >= current_date), "
           "  'created_at', iso_utc(h.created_at), 'updated_at', iso_utc(h.updated_at) "
           ")::text "
           "FROM hotels h JOIN users hu ON hu.id = h.owner_id WHERE TRUE ";
}

// Pickup: sold = rooms in accepted quotes, held = rooms in quotes still in progress.
// At risk = rooms still to sell before the attrition allowance is reached; exposure = what
// those rooms would cost if nothing more sells.
std::string roomBlockSelect() {
    return "SELECT json_build_object("
           "  'id', b.id, 'room_type', b.room_type, 'rooms', b.rooms, "
           "  'check_in', b.check_in, 'check_out', b.check_out, 'nights', b.check_out - b.check_in, "
           "  'net_rate', b.net_rate::text, 'currency', b.currency, 'breakfast', b.breakfast, "
           "  'distance_km', b.distance_km::text, 'release_date', b.release_date, "
           "  'days_to_release', b.release_date - current_date, "
           "  'attrition_pct', b.attrition_pct, 'cancellation_terms', b.cancellation_terms, "
           "  'status', b.status, 'notes', b.notes, "
           "  'list_rate', round(b.net_rate * (1 + (rule_for_event(b.event_id)).markup_pct / 100), 2)::text, "
           "  'sold', p.sold, 'held', p.held, 'available', b.rooms - p.sold, "
           "  'at_risk', CASE WHEN b.status = 'contracted' THEN "
           "               GREATEST(0, (b.rooms * (100 - b.attrition_pct) + 99) / 100 - p.sold) ELSE 0 END, "
           "  'exposure', (CASE WHEN b.status = 'contracted' THEN "
           "               GREATEST(0, (b.rooms * (100 - b.attrition_pct) + 99) / 100 - p.sold) ELSE 0 END "
           "               * (b.check_out - b.check_in) * b.net_rate)::numeric(14,2)::text, "
           "  'hotel', json_build_object('id', h.id, 'name', h.name, 'city', h.city, 'state', h.state, "
           "     'stars', h.stars, 'is_demo', h.is_demo), "
           "  'event', json_build_object('id', e.id, 'name', e.name, 'start_date', e.start_date, "
           "                             'end_date', e.end_date, 'city', e.city), "
           "  'owner', " + person("bu") + ", "
           "  'created_at', iso_utc(b.created_at), 'updated_at', iso_utc(b.updated_at) "
           ")::text "
           "FROM room_blocks b "
           "JOIN hotels h ON h.id = b.hotel_id "
           "JOIN events e ON e.id = b.event_id "
           "JOIN users bu ON bu.id = b.owner_id "
           "CROSS JOIN LATERAL (SELECT block_rooms(b.id, ARRAY['accepted']) AS sold, "
           "   block_rooms(b.id, ARRAY['pending_approval', 'approved', 'sent']) AS held) p "
           "WHERE TRUE ";
}

std::string quoteSelect() {
    return "SELECT json_build_object("
           "  'id', q.id, 'number', q.number, 'version', q.version, 'status', q.status, "
           "  'currency', q.currency, 'valid_until', q.valid_until, "
           "  'discount_pct', q.discount_pct::text, 'notes', q.notes, "
           "  'cost_total', q.cost_total::text, 'subtotal', q.subtotal::text, "
           "  'discount_total', q.discount_total::text, 'total', q.total::text, "
           "  'floor_pct', COALESCE(q.floor_pct, (rule_for_event(o.event_id)).floor_pct)::text, "
           "  'discount_limit_pct', COALESCE(q.discount_limit_pct, "
           "                                 (rule_for_event(o.event_id)).discount_limit_pct)::text, "
           "  'needs_discount_approval', q.needs_discount_approval, "
           "  'needs_floor_approval', q.needs_floor_approval, "
           "  'discount_approved_by', " + person("qd") + ", "
           "  'floor_approved_by', " + person("qf") + ", "
           "  'review_note', q.review_note, 'decline_reason', q.decline_reason, "
           "  'submitted_at', iso_utc(q.submitted_at), 'approved_at', iso_utc(q.approved_at), "
           "  'sent_at', iso_utc(q.sent_at), 'decided_at', iso_utc(q.decided_at), "
           "  'line_count', (SELECT count(*) FROM quote_lines l WHERE l.quote_id = q.id), "
           "  'booking_id', (SELECT bk.id FROM bookings bk WHERE bk.quote_id = q.id), "
           "  'opportunity', json_build_object('id', o.id, 'title', o.title, 'stage', o.stage, "
           "     'owner_id', o.owner_id, "
           "     'company', json_build_object('id', oc.id, 'name', oc.name), "
           "     'contact', CASE WHEN oct.id IS NULL THEN NULL ELSE json_build_object("
           "                  'id', oct.id, 'full_name', oct.full_name, 'email', oct.email) END, "
           "     'event', CASE WHEN oe.id IS NULL THEN NULL ELSE json_build_object("
           "                'id', oe.id, 'name', oe.name, 'start_date', oe.start_date, "
           "                'end_date', oe.end_date, 'city', oe.city) END), "
           "  'owner', " + person("qu") + ", "
           "  'created_at', iso_utc(q.created_at), 'updated_at', iso_utc(q.updated_at) "
           ")::text "
           "FROM quotes q "
           "JOIN opportunities o ON o.id = q.opportunity_id "
           "JOIN companies oc ON oc.id = o.company_id "
           "LEFT JOIN contacts oct ON oct.id = o.contact_id "
           "LEFT JOIN events oe ON oe.id = o.event_id "
           "JOIN users qu ON qu.id = q.owner_id "
           "LEFT JOIN users qd ON qd.id = q.discount_approved_by "
           "LEFT JOIN users qf ON qf.id = q.floor_approved_by "
           "WHERE TRUE ";
}

std::string quoteLineSelect() {
    return "SELECT json_build_object("
           "  'id', l.id, 'position', l.position, 'kind', l.kind, 'description', l.description, "
           "  'quantity', l.quantity, 'nights', l.nights, "
           "  'unit_cost', l.unit_cost::text, 'unit_price', l.unit_price::text, "
           "  'line_total', (l.quantity * l.nights * l.unit_price)::numeric(14,2)::text, "
           "  'room_block', CASE WHEN b.id IS NULL THEN NULL ELSE json_build_object("
           "     'id', b.id, 'room_type', b.room_type, 'check_in', b.check_in, "
           "     'check_out', b.check_out, 'breakfast', b.breakfast, "
           "     'hotel', json_build_object('id', h.id, 'name', h.name, 'stars', h.stars)) END "
           ")::text "
           "FROM quote_lines l "
           "LEFT JOIN room_blocks b ON b.id = l.room_block_id "
           "LEFT JOIN hotels h ON h.id = b.hotel_id WHERE TRUE ";
}

bool seesCost(const UserContext &ctx) { return ctx.permissions.allows("pricing.cost.read"); }

void stripBlockCost(Json::Value &block) {
    block.removeMember("net_rate");
    block.removeMember("exposure");
}

void decorateQuote(Json::Value &quote, bool withCost) {
    pricing::Totals t;
    t.costCents = cents(quote["cost_total"]);
    t.totalCents = cents(quote["total"]);
    t.marginCents = t.totalCents - t.costCents;
    if (t.totalCents > 0) {
        // Same rounding as computeTotals: toward negative infinity.
        long long bp = t.marginCents * 10'000;
        long long q = bp / t.totalCents;
        if (bp % t.totalCents != 0 && bp < 0) --q;
        t.marginBp = static_cast<int>(q);
    }
    const int floorBp = percentBp(quote["floor_pct"].asString());
    quote["label"] = pricing::quoteLabel(quote["number"].asInt(), quote["version"].asInt());
    quote["margin_band"] = pricing::marginBand(t, floorBp);
    if (withCost) {
        quote["margin"] = pricing::fromCents(t.marginCents);
        quote["margin_pct"] = t.marginBp ? Json::Value(pricing::fromCents(*t.marginBp)) : Json::Value();
    } else {
        quote.removeMember("cost_total");
        if (quote.isMember("lines")) {
            for (auto &line : quote["lines"]) {
                line.removeMember("unit_cost");
            }
        }
    }
}

drogon::Task<Json::Value> fetchQuote(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                     core::Scope scope, const std::string &id) {
    const auto a = scopeArgs(ctx, scope);
    const auto rows = co_await db->execSqlCoro(
        quoteSelect() + " AND " + ownerScopeSql("o.owner_id") + " AND q.id = $4::uuid",
        a.userId, a.departmentId, a.scope, id);
    if (rows.empty()) {
        throw ApiError::notFound("Quote");
    }
    Json::Value quote = firstJson(rows);
    const auto lines = co_await db->execSqlCoro(
        quoteLineSelect() + " AND l.quote_id = $1::uuid ORDER BY l.position, l.created_at", id);
    quote["lines"] = allJson(lines);
    co_return quote;
}

drogon::Task<Json::Value> fetchRoomBlock(const drogon::orm::DbClientPtr &db, const std::string &id) {
    const auto rows = co_await db->execSqlCoro(roomBlockSelect() + " AND b.id = $1::uuid", id);
    if (rows.empty()) {
        throw ApiError::notFound("Room block");
    }
    co_return firstJson(rows);
}

drogon::Task<pricing::Rule> ruleForEvent(const drogon::orm::DbClientPtr &db, const std::string &eventId) {
    const auto rows = co_await db->execSqlCoro(
        "SELECT r.markup_pct::text AS m, r.floor_pct::text AS f, r.discount_limit_pct::text AS d "
        "FROM rule_for_event(NULLIF($1, '')::uuid) r",
        eventId);
    pricing::Rule rule;
    if (!rows.empty() && !rows[0]["m"].isNull()) {
        rule.markupBp = percentBp(rows[0]["m"].as<std::string>());
        rule.floorBp = percentBp(rows[0]["f"].as<std::string>());
        rule.discountLimitBp = percentBp(rows[0]["d"].as<std::string>());
    }
    co_return rule;
}

drogon::Task<> recalcQuote(const drogon::orm::DbClientPtr &db, const std::string &quoteId) {
    const auto head = co_await db->execSqlCoro(
        "SELECT discount_pct::text AS d FROM quotes WHERE id = $1::uuid", quoteId);
    if (head.empty()) {
        throw ApiError::notFound("Quote");
    }
    const auto rows = co_await db->execSqlCoro(
        "SELECT quantity, nights, unit_cost::text AS c, unit_price::text AS p "
        "FROM quote_lines WHERE quote_id = $1::uuid",
        quoteId);
    std::vector<pricing::Line> lines;
    for (const auto &r : rows) {
        lines.push_back({.quantity = r["quantity"].as<int>(),
                         .nights = r["nights"].as<int>(),
                         .unitCostCents = pricing::toCents(r["c"].as<std::string>()).value_or(0),
                         .unitPriceCents = pricing::toCents(r["p"].as<std::string>()).value_or(0)});
    }
    const auto t = pricing::computeTotals(lines, percentBp(head[0]["d"].as<std::string>()));
    co_await db->execSqlCoro(
        "UPDATE quotes SET cost_total = $2::numeric, subtotal = $3::numeric, "
        "discount_total = $4::numeric, total = $5::numeric, updated_at = now() WHERE id = $1::uuid",
        quoteId, pricing::fromCents(t.costCents), pricing::fromCents(t.subtotalCents),
        pricing::fromCents(t.discountCents), pricing::fromCents(t.totalCents));
}

}  // namespace erp::http
