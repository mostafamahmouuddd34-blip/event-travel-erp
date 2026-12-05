#include "http/dashboard_controller.h"

#include "http/api.h"
#include "core/bookings.h"
#include "core/sales.h"
#include "http/auth.h"
#include "http/records.h"
#include "http/pricing_queries.h"
#include "http/sales_queries.h"

namespace erp::http {
namespace {

using core::Scope;

// Shared scope rule over users `u`: $1 caller id, $2 caller department ('' = none), $3 scope.
const char *kUserScope =
    "(CASE $3::int WHEN 4 THEN TRUE "
    " WHEN 3 THEN (u.department_id = NULLIF($2, '')::int OR u.id = $1::uuid) "
    " WHEN 2 THEN (u.manager_id = $1::uuid OR u.id = $1::uuid) "
    " ELSE u.id = $1::uuid END)";

const char *kIso = "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'";

std::string iso(const std::string &column) {
    return "to_char(" + column + " AT TIME ZONE 'UTC', " + kIso + ")";
}

Json::Value nullable(const drogon::orm::Field &f) {
    return f.isNull() ? Json::Value() : Json::Value(f.as<std::string>());
}

Json::Value activityRows(const drogon::orm::Result &rows) {
    Json::Value list(Json::arrayValue);
    for (const auto &row : rows) {
        Json::Value a;
        a["id"] = row["id"].as<std::string>();
        a["action"] = row["action"].as<std::string>();
        a["entity_type"] = row["entity_type"].as<std::string>();
        a["entity_id"] = nullable(row["entity_id"]);
        a["actor_name"] = nullable(row["actor_name"]);
        a["occurred_at"] = row["occurred_at"].as<std::string>();
        list.append(a);
    }
    return list;
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> DashboardController::get(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    auto db = drogon::app().getDbClient();
    const std::string dept = ctx->departmentId ? std::to_string(*ctx->departmentId) : "";
    Json::Value out;

    // --- Always: who I am and what I did recently -------------------------------------------
    const auto me = co_await db->execSqlCoro(
        "SELECT u.full_name, d.code AS department, " + iso("u.last_login_at") +
            " AS last_login_at, "
            "COALESCE(json_agg(r.code ORDER BY r.code) FILTER (WHERE r.code IS NOT NULL), "
            "'[]')::text AS roles, "
            "(SELECT " + iso("s.expires_at") + " FROM sessions s WHERE s.id = $2::uuid) "
            "  AS session_expires_at "
            "FROM users u LEFT JOIN departments d ON d.id = u.department_id "
            "LEFT JOIN user_roles ur ON ur.user_id = u.id LEFT JOIN roles r ON r.id = ur.role_id "
            "WHERE u.id = $1::uuid GROUP BY u.id, d.code",
        ctx->userId, ctx->sessionId);
    out["me"]["full_name"] = me[0]["full_name"].as<std::string>();
    out["me"]["department"] = nullable(me[0]["department"]);
    out["me"]["last_login_at"] = nullable(me[0]["last_login_at"]);
    out["me"]["session_expires_at"] = nullable(me[0]["session_expires_at"]);
    out["me"]["roles"] = parseJson(me[0]["roles"].as<std::string>());

    const auto mine = co_await db->execSqlCoro(
        "SELECT a.id::text AS id, a.action, a.entity_type, a.entity_id, NULL::text AS actor_name, " +
            iso("a.occurred_at") +
            " AS occurred_at FROM audit_log a WHERE a.actor_user_id = $1::uuid "
            "ORDER BY a.id DESC LIMIT 8",
        ctx->userId);
    out["my_activity"] = activityRows(mine);

    // Access summary: modules the user can open, with the widest scope held in each.
    Json::Value access(Json::objectValue);
    for (const auto &[key, scope] : ctx->permissions.all()) {
        const std::string module = key.substr(0, key.find('.'));
        const std::string current = access.get(module, "").asString();
        const std::string name(core::scopeName(scope));
        static const std::vector<std::string> order = {"own", "team", "department", "all"};
        auto rank = [&](const std::string &s) {
            return std::find(order.begin(), order.end(), s) - order.begin();
        };
        if (current.empty() || rank(name) > rank(current)) {
            access[module] = name;
        }
    }
    out["access"] = access;

    // --- People (users.read) -------------------------------------------------------------------
    if (const Scope scope = ctx->permissions.scopeFor("users.read"); scope != Scope::None) {
        const std::string s = std::to_string(static_cast<int>(scope));
        const auto totals = co_await db->execSqlCoro(
            std::string("SELECT count(*)::int AS total, "
                        "count(*) FILTER (WHERE u.is_active)::int AS active, "
                        "count(*) FILTER (WHERE u.locked_until > now())::int AS locked, "
                        "count(*) FILTER (WHERE u.last_login_at > now() - interval '7 days')::int "
                        "  AS signed_in_7d "
                        "FROM users u WHERE ") + kUserScope,
            ctx->userId, dept, s);
        Json::Value people;
        people["scope"] = std::string(core::scopeName(scope));
        people["total"] = totals[0]["total"].as<int>();
        people["active"] = totals[0]["active"].as<int>();
        people["locked"] = totals[0]["locked"].as<int>();
        people["signed_in_7d"] = totals[0]["signed_in_7d"].as<int>();

        const auto byDept = co_await db->execSqlCoro(
            std::string("SELECT COALESCE(d.code, 'none') AS department, count(*)::int AS n "
                        "FROM users u LEFT JOIN departments d ON d.id = u.department_id "
                        "WHERE u.is_active AND ") + kUserScope +
                " GROUP BY d.code, d.id ORDER BY d.id NULLS LAST",
            ctx->userId, dept, s);
        people["by_department"] = Json::Value(Json::arrayValue);
        for (const auto &row : byDept) {
            Json::Value d;
            d["department"] = row["department"].as<std::string>();
            d["count"] = row["n"].as<int>();
            people["by_department"].append(d);
        }

        const auto recent = co_await db->execSqlCoro(
            "SELECT u.id, u.full_name, " + iso("u.last_login_at") +
                " AS last_login_at FROM users u WHERE u.is_active AND " + kUserScope +
                " ORDER BY u.last_login_at DESC NULLS LAST LIMIT 6",
            ctx->userId, dept, s);
        people["recently_active"] = Json::Value(Json::arrayValue);
        for (const auto &row : recent) {
            Json::Value p;
            p["id"] = row["id"].as<std::string>();
            p["full_name"] = row["full_name"].as<std::string>();
            p["last_login_at"] = nullable(row["last_login_at"]);
            people["recently_active"].append(p);
        }
        out["people"] = people;
    }

    // --- Roles (roles.read) --------------------------------------------------------------------
    if (ctx->permissions.allows("roles.read")) {
        const auto roles = co_await db->execSqlCoro(
            "SELECT r.code, count(u.id)::int AS n FROM roles r "
            "LEFT JOIN user_roles ur ON ur.role_id = r.id "
            "LEFT JOIN users u ON u.id = ur.user_id AND u.is_active "
            "GROUP BY r.id ORDER BY count(u.id) DESC, r.id");
        out["roles"] = Json::Value(Json::arrayValue);
        for (const auto &row : roles) {
            Json::Value r;
            r["code"] = row["code"].as<std::string>();
            r["active_users"] = row["n"].as<int>();
            out["roles"].append(r);
        }
    }

    // --- Security and activity (audit.read) -----------------------------------------------------
    if (const Scope scope = ctx->permissions.scopeFor("audit.read"); scope != Scope::None) {
        const std::string s = std::to_string(static_cast<int>(scope));
        const std::string auditScope =
            "(CASE $3::int WHEN 4 THEN TRUE "
            " WHEN 3 THEN u.department_id = NULLIF($2, '')::int "
            " ELSE a.actor_user_id = $1::uuid END)";
        const auto counts = co_await db->execSqlCoro(
            "SELECT "
            "count(*) FILTER (WHERE a.action = 'auth.login_failed')::int AS failed_24h, "
            "count(*) FILTER (WHERE a.action = 'auth.login')::int AS logins_24h, "
            "count(*) FILTER (WHERE a.action NOT LIKE 'auth.%')::int AS changes_24h "
            "FROM audit_log a LEFT JOIN users u ON u.id = a.actor_user_id "
            "WHERE a.occurred_at > now() - interval '24 hours' AND " + auditScope,
            ctx->userId, dept, s);
        Json::Value security;
        security["scope"] = std::string(core::scopeName(scope));
        security["failed_logins_24h"] = counts[0]["failed_24h"].as<int>();
        security["logins_24h"] = counts[0]["logins_24h"].as<int>();
        security["changes_24h"] = counts[0]["changes_24h"].as<int>();
        out["security"] = security;

        const auto recent = co_await db->execSqlCoro(
            "SELECT a.id::text AS id, a.action, a.entity_type, a.entity_id, "
            "u.full_name AS actor_name, " + iso("a.occurred_at") + " AS occurred_at "
            "FROM audit_log a LEFT JOIN users u ON u.id = a.actor_user_id WHERE " + auditScope +
                " ORDER BY a.id DESC LIMIT 10",
            ctx->userId, dept, s);
        out["recent_activity"] = activityRows(recent);
    }

    // --- Sales: leads, pipeline, my follow-ups, upcoming events (each within scope) ---------
    if (const Scope scope = ctx->permissions.scopeFor("leads.read"); scope != Scope::None) {
        const auto a = scopeArgs(*ctx, scope);
        const auto rows = co_await db->execSqlCoro(
            "SELECT l.status, count(*)::int AS n, "
            "  count(*) FILTER (WHERE l.owner_id IS NULL)::int AS unassigned, "
            "  count(*) FILTER (WHERE l.owner_id = $1::uuid)::int AS mine "
            "FROM leads l WHERE " + leadScopeSql() + " GROUP BY l.status",
            a.userId, a.departmentId, a.scope);
        Json::Value leads;
        leads["scope"] = std::string(core::scopeName(scope));
        Json::Value byStatus(Json::objectValue);
        for (const auto &st : core::sales::leadStatuses()) byStatus[st] = 0;
        int open = 0, unassigned = 0, mine = 0;
        for (const auto &row : rows) {
            const auto st = row["status"].as<std::string>();
            byStatus[st] = row["n"].as<int>();
            if (st != "converted" && st != "disqualified") {
                open += row["n"].as<int>();
                unassigned += row["unassigned"].as<int>();
                mine += row["mine"].as<int>();
            }
        }
        leads["by_status"] = byStatus;
        leads["open"] = open;
        leads["unassigned"] = unassigned;
        leads["mine_open"] = mine;
        out["leads"] = leads;
    }

    if (const Scope scope = ctx->permissions.scopeFor("pipeline.read"); scope != Scope::None) {
        const auto a = scopeArgs(*ctx, scope);
        const auto rows = co_await db->execSqlCoro(
            "SELECT o.currency, "
            "  count(*) FILTER (WHERE o.stage NOT IN ('won', 'lost'))::int AS open_n, "
            "  COALESCE(sum(o.estimated_value) FILTER (WHERE o.stage NOT IN ('won', 'lost')), 0)::numeric(14,2)::text AS open_total, "
            "  COALESCE(sum(o.estimated_value * CASE o.stage WHEN 'prospecting' THEN 0.10 "
            "      WHEN 'proposal' THEN 0.40 WHEN 'negotiation' THEN 0.70 ELSE 0 END), 0)::numeric(14,2)::text AS weighted, "
            "  count(*) FILTER (WHERE o.stage = 'won' AND o.closed_at >= date_trunc('month', now()))::int AS won_n, "
            "  COALESCE(sum(o.estimated_value) FILTER (WHERE o.stage = 'won' "
            "      AND o.closed_at >= date_trunc('month', now())), 0)::numeric(14,2)::text AS won_total "
            "FROM opportunities o WHERE " + ownerScopeSql("o.owner_id") + " GROUP BY o.currency "
            "ORDER BY count(*) DESC",
            a.userId, a.departmentId, a.scope);
        Json::Value pipeline;
        pipeline["scope"] = std::string(core::scopeName(scope));
        Json::Value openTotals(Json::objectValue), weighted(Json::objectValue), won(Json::objectValue);
        int openCount = 0, wonCount = 0;
        for (const auto &row : rows) {
            const auto cur = row["currency"].as<std::string>();
            openCount += row["open_n"].as<int>();
            wonCount += row["won_n"].as<int>();
            openTotals[cur] = row["open_total"].as<std::string>();
            weighted[cur] = row["weighted"].as<std::string>();
            won[cur] = row["won_total"].as<std::string>();
        }
        pipeline["open_count"] = openCount;
        pipeline["open_totals"] = openTotals;
        pipeline["weighted_totals"] = weighted;
        pipeline["won_this_month_count"] = wonCount;
        pipeline["won_this_month_totals"] = won;
        out["pipeline"] = pipeline;
    }

    if (ctx->permissions.allows("leads.read") || ctx->permissions.allows("crm.read") ||
        ctx->permissions.allows("pipeline.read")) {
        const auto counts = co_await db->execSqlCoro(
            "SELECT count(*)::int AS open, "
            "  count(*) FILTER (WHERE due_at < now())::int AS overdue, "
            "  count(*) FILTER (WHERE due_at >= now() AND due_at < now() + interval '1 day')::int AS due_soon "
            "FROM activities WHERE owner_id = $1::uuid AND kind = 'task' AND done_at IS NULL",
            ctx->userId);
        const auto next = co_await db->execSqlCoro(
            activitySelect() + " AND a.owner_id = $1::uuid AND a.kind = 'task' AND a.done_at IS NULL "
                               "ORDER BY a.due_at NULLS LAST LIMIT 5",
            ctx->userId);
        Json::Value tasks;
        tasks["open"] = counts[0]["open"].as<int>();
        tasks["overdue"] = counts[0]["overdue"].as<int>();
        tasks["due_soon"] = counts[0]["due_soon"].as<int>();
        tasks["next"] = allJson(next);
        out["tasks"] = tasks;
    }

    if (ctx->permissions.allows("events.read")) {
        const auto rows = co_await db->execSqlCoro(
            "SELECT json_build_object('id', e.id, 'name', e.name, 'city', e.city, "
            "  'country', e.country, 'start_date', e.start_date, 'end_date', e.end_date, "
            "  'status', e.status, "
            "  'lead_count', (SELECT count(*) FROM leads l WHERE l.event_id = e.id))::text "
            "FROM events e WHERE e.end_date >= current_date AND e.status <> 'archived' "
            "  AND ($1::boolean OR e.status = 'approved') "
            "ORDER BY e.start_date LIMIT 5",
            std::string(core::sales::seesDraftEvents(ctx->permissions) ? "true" : "false"));
        out["upcoming_events"] = allJson(rows);
    }

    // --- Hotel inventory: rooms contracted for events still ahead, and blocks whose release
    // date is close while rooms are still at risk.
    if (ctx->permissions.allows("hotels.read")) {
        const bool withCost = seesCost(*ctx);
        const auto totals = co_await db->execSqlCoro(
            "SELECT COALESCE(sum(b.rooms), 0)::int AS rooms, "
            "  COALESCE(sum(block_rooms(b.id, ARRAY['accepted'])), 0)::int AS sold, "
            "  COALESCE(sum(block_rooms(b.id, ARRAY['pending_approval', 'approved', 'sent'])), 0)::int AS held, "
            "  COALESCE(sum(GREATEST(0, (b.rooms * (100 - b.attrition_pct) + 99) / 100 "
            "      - block_rooms(b.id, ARRAY['accepted']))), 0)::int AS at_risk "
            "FROM room_blocks b WHERE b.status = 'contracted' AND b.check_out >= current_date");
        const auto exposure = co_await db->execSqlCoro(
            "SELECT b.currency, sum(GREATEST(0, (b.rooms * (100 - b.attrition_pct) + 99) / 100 "
            "  - block_rooms(b.id, ARRAY['accepted'])) * (b.check_out - b.check_in) * b.net_rate)::numeric(14,2)::text AS total "
            "FROM room_blocks b WHERE b.status = 'contracted' AND b.check_out >= current_date "
            "GROUP BY b.currency HAVING sum(GREATEST(0, (b.rooms * (100 - b.attrition_pct) + 99) / 100 "
            "  - block_rooms(b.id, ARRAY['accepted']))) > 0");
        const auto releases = co_await db->execSqlCoro(
            roomBlockSelect() + " AND b.status = 'contracted' AND b.release_date >= current_date "
                                "AND b.release_date < current_date + 45 "
                                "ORDER BY b.release_date, h.name LIMIT 5");
        Json::Value inventory;
        inventory["rooms"] = totals[0]["rooms"].as<int>();
        inventory["sold"] = totals[0]["sold"].as<int>();
        inventory["held"] = totals[0]["held"].as<int>();
        inventory["at_risk"] = totals[0]["at_risk"].as<int>();
        if (withCost) {
            Json::Value byCurrency(Json::objectValue);
            for (const auto &row : exposure) byCurrency[row["currency"].as<std::string>()] = row["total"].as<std::string>();
            inventory["exposure_totals"] = byCurrency;
        }
        Json::Value next = allJson(releases);
        if (!withCost) for (auto &b : next) stripBlockCost(b);
        inventory["releasing_soon"] = next;
        out["inventory"] = inventory;
    }

    // --- Quotes: mine in progress, and those waiting for an approval I can give.
    if (const Scope scope = ctx->permissions.scopeFor("packages.read"); scope != Scope::None) {
        const auto a = scopeArgs(*ctx, scope);
        const auto counts = co_await db->execSqlCoro(
            "SELECT count(*) FILTER (WHERE q.status = 'draft')::int AS draft, "
            "  count(*) FILTER (WHERE q.status = 'pending_approval')::int AS pending, "
            "  count(*) FILTER (WHERE q.status = 'approved')::int AS approved, "
            "  count(*) FILTER (WHERE q.status = 'sent')::int AS sent, "
            "  count(*) FILTER (WHERE q.status = 'accepted' AND q.decided_at >= date_trunc('month', now()))::int AS accepted "
            "FROM quotes q JOIN opportunities o ON o.id = q.opportunity_id WHERE " + ownerScopeSql("o.owner_id"),
            a.userId, a.departmentId, a.scope);
        Json::Value quotes;
        quotes["scope"] = std::string(core::scopeName(scope));
        for (const char *k : {"draft", "pending", "approved", "sent", "accepted"}) {
            quotes[k == std::string("accepted") ? "accepted_this_month" : k] = counts[0][k].as<int>();
        }
        // Waiting for me: pending quotes where my approval grant reaches the deal owner and I
        // did not write the quote.
        int waiting = 0;
        const auto discountScope = ctx->permissions.scopeFor("pricing.discount.approve");
        const auto floorScope = ctx->permissions.scopeFor("pricing.floor.approve");
        if (discountScope != Scope::None || floorScope != Scope::None) {
            const auto d = scopeArgs(*ctx, discountScope == Scope::None ? Scope::Own : discountScope);
            const auto f = scopeArgs(*ctx, floorScope == Scope::None ? Scope::Own : floorScope);
            std::string discountReach = ownerScopeSql("o.owner_id");
            std::string floorReach = ownerScopeSql("o.owner_id");
            // The floor check reuses the same placeholders with its own scope value in $4.
            const auto pos = floorReach.find("$3::int");
            floorReach.replace(pos, 7, "$4::int");
            const auto rows = co_await db->execSqlCoro(
                "SELECT count(*)::int AS n FROM quotes q JOIN opportunities o ON o.id = q.opportunity_id "
                "WHERE q.status = 'pending_approval' AND q.owner_id <> $1::uuid AND ("
                "  ($5::boolean AND q.needs_discount_approval AND q.discount_approved_by IS NULL AND " + discountReach + ") OR "
                "  ($6::boolean AND q.needs_floor_approval AND q.floor_approved_by IS NULL AND " + floorReach + "))",
                d.userId, d.departmentId, d.scope, f.scope,
                std::string(discountScope != Scope::None ? "true" : "false"),
                std::string(floorScope != Scope::None ? "true" : "false"));
            waiting = rows[0]["n"].as<int>();
        }
        quotes["waiting_for_me"] = waiting;
        out["quotes"] = quotes;
    }

    // --- Bookings: what operations still have to sort out, and rooming lists due soon.
    if (const Scope scope = ctx->permissions.scopeFor("bookings.read"); scope != Scope::None) {
        const auto a = scopeArgs(*ctx, scope);
        const std::string reach = "(" + ownerScopeSql("o.owner_id") + " OR b.assignee_id = $1::uuid)";
        const auto counts = co_await db->execSqlCoro(
            "SELECT count(*) FILTER (WHERE b.status = 'pending')::int AS pending, "
            "  count(*) FILTER (WHERE b.status = 'processing')::int AS processing, "
            "  count(*) FILTER (WHERE b.status = 'confirmed')::int AS confirmed, "
            "  COALESCE(sum(r.unconfirmed) FILTER (WHERE b.status IN ('pending', 'processing')), 0)::int "
            "    AS rooms_unconfirmed, "
            "  COALESCE(sum(r.unnamed) FILTER (WHERE b.status IN ('pending', 'processing')), 0)::int AS rooms_unnamed, "
            // Deals the client said yes to that Sales has not booked yet.
            "  (SELECT count(*) FROM quotes q JOIN opportunities o ON o.id = q.opportunity_id "
            "   WHERE q.status = 'accepted' AND NOT EXISTS (SELECT 1 FROM bookings x WHERE x.quote_id = q.id) "
            "     AND " + ownerScopeSql("o.owner_id") + ")::int AS awaiting_booking "
            "FROM bookings b JOIN opportunities o ON o.id = b.opportunity_id "
            "LEFT JOIN LATERAL (SELECT "
            "    sum(br.rooms) FILTER (WHERE br.confirmation_no IS NULL) AS unconfirmed, "
            "    sum(br.rooms) - (SELECT count(DISTINCT (g.booking_room_id, g.room_no)) FROM booking_guests g "
            "        JOIN booking_rooms gr ON gr.id = g.booking_room_id "
            "        WHERE g.booking_id = b.id AND g.room_no <= gr.rooms) AS unnamed "
            "  FROM booking_rooms br WHERE br.booking_id = b.id) r ON TRUE "
            "WHERE " + reach,
            a.userId, a.departmentId, a.scope);
        // Rooming lists the hotels need within two weeks, or are already late on.
        const auto due = co_await db->execSqlCoro(
            "SELECT json_build_object('id', b.id, 'number', b.number, 'company', oc.name, "
            "  'event', oe.name, 'rooming_due', d.due, "
            "  'rooms_total', d.rooms, "
            "  'rooms_named', (SELECT count(DISTINCT (g.booking_room_id, g.room_no)) FROM booking_guests g "
            "      JOIN booking_rooms gr ON gr.id = g.booking_room_id "
            "      WHERE g.booking_id = b.id AND g.room_no <= gr.rooms))::text "
            "FROM bookings b JOIN opportunities o ON o.id = b.opportunity_id "
            "JOIN companies oc ON oc.id = o.company_id LEFT JOIN events oe ON oe.id = o.event_id "
            "JOIN LATERAL (SELECT min(COALESCE(rb.release_date, rb.check_in - 14)) AS due, sum(br.rooms) AS rooms "
            "  FROM booking_rooms br JOIN room_blocks rb ON rb.id = br.room_block_id "
            "  WHERE br.booking_id = b.id AND br.rooms > 0) d ON d.due IS NOT NULL "
            "WHERE b.status IN ('pending', 'processing') AND d.due <= current_date + 14 AND " + reach +
                " ORDER BY d.due, b.number LIMIT 5",
            a.userId, a.departmentId, a.scope);
        Json::Value bookings;
        bookings["scope"] = std::string(core::scopeName(scope));
        for (const char *k : {"pending", "processing", "confirmed", "rooms_unconfirmed", "rooms_unnamed",
                              "awaiting_booking"}) {
            bookings[k] = counts[0][k].as<int>();
        }
        Json::Value list = allJson(due);
        for (auto &b : list) b["label"] = core::bookings::bookingLabel(b["number"].asInt());
        bookings["rooming_due"] = list;
        out["bookings"] = bookings;
    }

    co_return jsonResponse(out);
}

}  // namespace erp::http
