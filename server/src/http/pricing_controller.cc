#include "http/pricing_controller.h"

#include "core/pricing.h"
#include "core/validation.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/pricing_queries.h"
#include "http/records.h"

#include <cctype>
#include <regex>

namespace erp::http {
namespace {

namespace pricing = core::pricing;

const char *kRuleJson =
    "json_build_object('event', CASE WHEN e.id IS NULL THEN NULL ELSE json_build_object("
    "  'id', e.id, 'name', e.name, 'start_date', e.start_date, 'city', e.city) END, "
    "  'markup_pct', r.markup_pct::text, 'floor_pct', r.floor_pct::text, "
    "  'discount_limit_pct', r.discount_limit_pct::text, "
    "  'updated_by', CASE WHEN u.id IS NULL THEN NULL ELSE json_build_object('id', u.id, 'full_name', u.full_name) END, "
    "  'updated_at', iso_utc(r.updated_at))::text";

drogon::Task<Json::Value> pricingState(const drogon::orm::DbClientPtr &db) {
    const auto rules = co_await db->execSqlCoro(
        std::string("SELECT ") + kRuleJson +
        " FROM price_rules r LEFT JOIN events e ON e.id = r.event_id "
        "LEFT JOIN users u ON u.id = r.updated_by ORDER BY r.event_id NULLS FIRST, e.start_date");
    Json::Value out;
    out["events"] = Json::Value(Json::arrayValue);
    for (const auto &rule : allJson(rules)) {
        if (rule["event"].isNull()) {
            out["default"] = rule;
        } else {
            out["events"].append(rule);
        }
    }
    const auto rates = co_await db->execSqlCoro(
        "SELECT json_build_object('currency', f.currency, 'usd_rate', f.usd_rate::text, "
        "  'updated_by', CASE WHEN u.id IS NULL THEN NULL ELSE json_build_object('id', u.id, 'full_name', u.full_name) END, "
        "  'updated_at', iso_utc(f.updated_at))::text "
        "FROM fx_rates f LEFT JOIN users u ON u.id = f.updated_by ORDER BY f.currency <> 'USD', f.currency");
    out["fx"] = allJson(rates);
    co_return out;
}

void checkPercent(const Json::Value &values, const char *field, int maxBp, const std::string &label) {
    const int bp = percentBp(values[field].asString());
    if (bp > maxBp) {
        throw ApiError::badRequest("invalid_field", label + " is too high");
    }
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> PricingController::get(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("pricing.read");
    co_return jsonResponse(co_await pricingState(drogon::app().getDbClient()));
}

drogon::Task<drogon::HttpResponsePtr> PricingController::putRule(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("pricing.write");
    const auto &body = requireJsonBody(req);
    const Json::Value values = normalizeOrThrow(body, pricing::priceRuleFields(), true);
    checkPercent(values, "markup_pct", 100'000, "Markup");
    checkPercent(values, "floor_pct", 9'900, "Margin floor");
    checkPercent(values, "discount_limit_pct", 10'000, "Discount limit");
    const std::string eventId = core::toLower(optString(body, "event_id").value_or(""));
    if (!eventId.empty() && !core::isUuid(eventId)) {
        throw ApiError::badRequest("invalid_field", "event_id must be a record id");
    }

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    if (!eventId.empty() && (co_await tx->execSqlCoro("SELECT 1 FROM events WHERE id = $1::uuid", eventId)).empty()) {
        throw ApiError::badRequest("invalid_event", "Unknown event");
    }
    const Json::Value before = co_await pricingState(tx.get());
    const std::string m = values["markup_pct"].asString();
    const std::string f = values["floor_pct"].asString();
    const std::string d = values["discount_limit_pct"].asString();
    if (eventId.empty()) {
        co_await tx->execSqlCoro(
            "UPDATE price_rules SET markup_pct = $1::numeric, floor_pct = $2::numeric, "
            "discount_limit_pct = $3::numeric, updated_by = $4::uuid, updated_at = now() "
            "WHERE event_id IS NULL",
            m, f, d, ctx->userId);
    } else {
        co_await tx->execSqlCoro(
            "INSERT INTO price_rules (event_id, markup_pct, floor_pct, discount_limit_pct, updated_by) "
            "VALUES ($1::uuid, $2::numeric, $3::numeric, $4::numeric, $5::uuid) "
            "ON CONFLICT (event_id) WHERE event_id IS NOT NULL DO UPDATE SET "
            "markup_pct = EXCLUDED.markup_pct, floor_pct = EXCLUDED.floor_pct, "
            "discount_limit_pct = EXCLUDED.discount_limit_pct, updated_by = EXCLUDED.updated_by, "
            "updated_at = now()",
            eventId, m, f, d, ctx->userId);
    }
    const Json::Value after = co_await pricingState(tx.get());
    Json::Value change;
    change["event_id"] = eventId.empty() ? Json::Value() : Json::Value(eventId);
    change["markup_pct"] = m;
    change["floor_pct"] = f;
    change["discount_limit_pct"] = d;
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "pricing.rule",
                                   .entityType = "price_rule",
                                   .entityId = eventId.empty() ? std::nullopt : std::optional(eventId),
                                   .before = before, .after = change, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> PricingController::deleteRule(drogon::HttpRequestPtr req, std::string eventId) {
    const auto ctx = co_await requireUser(req);
    ctx->require("pricing.write");
    requireUuid(eventId, "Price rule");
    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const auto removed = co_await tx->execSqlCoro(
        std::string("DELETE FROM price_rules r USING (SELECT 1) x WHERE r.event_id = $1::uuid "
                    "RETURNING r.markup_pct::text AS m, r.floor_pct::text AS f, r.discount_limit_pct::text AS d"),
        eventId);
    if (removed.empty()) {
        throw ApiError::notFound("Price rule");
    }
    Json::Value before;
    before["markup_pct"] = removed[0]["m"].as<std::string>();
    before["floor_pct"] = removed[0]["f"].as<std::string>();
    before["discount_limit_pct"] = removed[0]["d"].as<std::string>();
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "pricing.rule_delete",
                                   .entityType = "price_rule", .entityId = eventId,
                                   .before = before, .ip = clientIp(req)});
    const Json::Value after = co_await pricingState(tx.get());
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> PricingController::putRate(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("pricing.write");
    const auto &body = requireJsonBody(req);
    std::string currency = core::trim(reqString(body, "currency"));
    for (auto &c : currency) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (!std::regex_match(currency, std::regex("^[A-Z]{3}$"))) {
        throw ApiError::badRequest("invalid_field", "currency must be a three-letter code");
    }
    if (currency == "USD") {
        throw ApiError::badRequest("base_currency", "US dollars are the base currency; their rate is always 1");
    }
    std::string rate;
    if (body["usd_rate"].isString()) rate = body["usd_rate"].asString();
    else if (body["usd_rate"].isNumeric()) rate = body["usd_rate"].asString();
    if (!std::regex_match(rate, std::regex("^[0-9]{1,10}(\\.[0-9]{1,8})?$")) ||
        rate.find_first_not_of("0.") == std::string::npos) {
        throw ApiError::badRequest("invalid_field", "usd_rate must be a positive number with up to 8 decimals");
    }

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    const auto old = co_await tx->execSqlCoro(
        "SELECT usd_rate::text AS r FROM fx_rates WHERE currency = $1", currency);
    co_await tx->execSqlCoro(
        "INSERT INTO fx_rates (currency, usd_rate, updated_by) VALUES ($1, $2::numeric, $3::uuid) "
        "ON CONFLICT (currency) DO UPDATE SET usd_rate = EXCLUDED.usd_rate, "
        "updated_by = EXCLUDED.updated_by, updated_at = now()",
        currency, rate, ctx->userId);
    Json::Value before, after;
    if (!old.empty()) before["usd_rate"] = old[0]["r"].as<std::string>();
    after["currency"] = currency;
    after["usd_rate"] = rate;
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "pricing.fx",
                                   .entityType = "fx_rate", .entityId = std::nullopt,
                                   .before = old.empty() ? Json::Value() : before, .after = after,
                                   .ip = clientIp(req)});
    const Json::Value state = co_await pricingState(tx.get());
    co_await tx.commit();
    co_return jsonResponse(state);
}

}  // namespace erp::http
