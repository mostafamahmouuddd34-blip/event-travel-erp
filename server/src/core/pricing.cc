#include "core/pricing.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>
#include <set>

namespace erp::core::pricing {

// 128-bit intermediates keep amount x basis-point products exact (a GCC/Clang extension).
__extension__ typedef __int128 Wide;

using T = FieldType;

const std::vector<std::string> &blockStatuses() {
    static const std::vector<std::string> v = {"tentative", "contracted", "released"};
    return v;
}

const std::vector<std::string> &quoteStatuses() {
    static const std::vector<std::string> v = {"draft",    "pending_approval", "approved", "sent",
                                               "accepted", "declined",         "superseded"};
    return v;
}

const std::vector<std::string> &lineKinds() {
    static const std::vector<std::string> v = {"room", "transfer", "pass", "meeting", "other"};
    return v;
}

const std::vector<FieldSpec> &hotelFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "name", .type = T::Text, .required = true},
        {.name = "city", .type = T::Text, .required = true, .maxLength = 100},
        {.name = "country", .type = T::Country, .required = true},
        {.name = "address", .type = T::Text, .maxLength = 300},
        {.name = "state", .type = T::Text, .maxLength = 100},
        {.name = "postal_code", .type = T::Text, .maxLength = 20},
        {.name = "stars", .type = T::Integer, .minInt = 1, .maxInt = 5},
        {.name = "website", .type = T::Url, .maxLength = 300},
        {.name = "phone", .type = T::Phone, .maxLength = 40},
        {.name = "email", .type = T::Email, .maxLength = 254},
        {.name = "contact_name", .type = T::Text},
        {.name = "notes", .type = T::LongText},
        {.name = "active", .type = T::Bool},
        {.name = "is_demo", .type = T::Bool},
    };
    return v;
}

const std::vector<FieldSpec> &roomBlockFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "hotel_id", .type = T::Uuid, .required = true},
        {.name = "event_id", .type = T::Uuid, .required = true},
        {.name = "room_type", .type = T::Text, .required = true, .maxLength = 100},
        {.name = "rooms", .type = T::Integer, .required = true, .minInt = 1, .maxInt = 10'000},
        {.name = "check_in", .type = T::Date, .required = true},
        {.name = "check_out", .type = T::Date, .required = true},
        {.name = "net_rate", .type = T::Money, .required = true},
        {.name = "currency", .type = T::Currency, .required = true},
        {.name = "breakfast", .type = T::Bool},
        {.name = "distance_km", .type = T::Money},
        {.name = "release_date", .type = T::Date},
        {.name = "attrition_pct", .type = T::Integer, .maxInt = 100},
        {.name = "cancellation_terms", .type = T::LongText},
        {.name = "status", .type = T::Enum, .options = blockStatuses()},
        {.name = "notes", .type = T::LongText},
    };
    return v;
}

const std::vector<FieldSpec> &priceRuleFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "markup_pct", .type = T::Money, .required = true},
        {.name = "floor_pct", .type = T::Money, .required = true},
        {.name = "discount_limit_pct", .type = T::Money, .required = true},
    };
    return v;
}

const std::vector<FieldSpec> &quoteFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "currency", .type = T::Currency},
        {.name = "valid_until", .type = T::Date},
        {.name = "discount_pct", .type = T::Money},
        {.name = "notes", .type = T::LongText},
    };
    return v;
}

const std::vector<FieldSpec> &quoteLineFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "kind", .type = T::Enum, .required = true, .options = lineKinds()},
        {.name = "room_block_id", .type = T::Uuid},
        {.name = "description", .type = T::Text, .maxLength = 300},
        {.name = "quantity", .type = T::Integer, .required = true, .minInt = 1, .maxInt = 10'000},
        {.name = "nights", .type = T::Integer, .minInt = 1, .maxInt = 365},
        {.name = "unit_cost", .type = T::Money},
        {.name = "unit_price", .type = T::Money},
    };
    return v;
}

std::optional<long long> toCents(const std::string &amount) {
    const bool negative = !amount.empty() && amount[0] == '-';
    auto normal = normalizeMoney(negative ? amount.substr(1) : amount);
    if (!normal) {
        return std::nullopt;
    }
    const auto dot = normal->find('.');
    const long long whole = std::stoll(normal->substr(0, dot));
    const long long cents = std::stoll(normal->substr(dot + 1));
    const long long value = whole * 100 + cents;
    return negative ? -value : value;
}

std::string fromCents(long long cents) {
    const bool negative = cents < 0;
    const long long abs = negative ? -cents : cents;
    std::string frac = std::to_string(abs % 100);
    if (frac.size() < 2) frac = "0" + frac;
    return std::string(negative ? "-" : "") + std::to_string(abs / 100) + "." + frac;
}

long long mulDivRound(long long a, long long b, long long c) {
    // 128-bit intermediate: amounts up to 10^12 cents times basis points stay exact.
    const Wide product = static_cast<Wide>(a) * b;
    const Wide half = c / 2;
    const Wide q = product >= 0 ? (product + half) / c : -((-product + half) / c);
    return static_cast<long long>(q);
}

int nightsBetween(const std::string &checkIn, const std::string &checkOut) {
    if (!isIsoDate(checkIn) || !isIsoDate(checkOut)) {
        return 0;
    }
    auto day = [](const std::string &s) {
        using namespace std::chrono;
        const year_month_day ymd{year{std::stoi(s.substr(0, 4))},
                                 month{static_cast<unsigned>(std::stoi(s.substr(5, 2)))},
                                 std::chrono::day{static_cast<unsigned>(std::stoi(s.substr(8, 2)))}};
        return sys_days{ymd}.time_since_epoch().count();
    };
    const auto n = day(checkOut) - day(checkIn);
    return n > 0 ? static_cast<int>(n) : 0;
}

int roomsAtRisk(int rooms, int attritionPct, int sold) {
    // Rooms that must be sold, rounded up: 15 rooms at 10% attrition must sell 14 (13.5).
    const int mustSell = (rooms * (100 - attritionPct) + 99) / 100;
    return std::max(0, mustSell - sold);
}

long long listPrice(long long costCents, int markupBp) {
    return costCents + mulDivRound(costCents, markupBp, 10'000);
}

Totals computeTotals(const std::vector<Line> &lines, int discountBp) {
    Totals t;
    for (const auto &line : lines) {
        const long long units = static_cast<long long>(line.quantity) * line.nights;
        t.costCents += units * line.unitCostCents;
        t.subtotalCents += units * line.unitPriceCents;
    }
    t.discountCents = mulDivRound(t.subtotalCents, discountBp, 10'000);
    t.totalCents = t.subtotalCents - t.discountCents;
    t.marginCents = t.totalCents - t.costCents;
    if (t.totalCents > 0) {
        const Wide bp = static_cast<Wide>(t.marginCents) * 10'000;
        // Round toward negative infinity so a margin of 9.999% never passes a 10% floor.
        Wide q = bp / t.totalCents;
        if (bp % t.totalCents != 0 && bp < 0) --q;
        t.marginBp = static_cast<int>(q);
    }
    return t;
}

ApprovalNeeds approvalsNeeded(const Totals &totals, int discountBp, const Rule &rule) {
    ApprovalNeeds needs;
    needs.discount = discountBp > rule.discountLimitBp;
    // A quote that charges nothing while it costs something is below any floor.
    needs.floor = totals.marginBp ? *totals.marginBp < rule.floorBp : totals.costCents > 0;
    return needs;
}

std::string marginBand(const Totals &totals, int floorBp) {
    if (!totals.marginBp) {
        return totals.costCents > 0 ? "below_floor" : "none";
    }
    if (*totals.marginBp < floorBp) return "below_floor";
    if (*totals.marginBp < floorBp + 500) return "low";
    return "healthy";
}

std::optional<std::string> checkQuoteAction(const std::string &status, const std::string &action) {
    static const std::map<std::string, std::set<std::string>> from = {
        {"edit", {"draft"}},
        {"submit", {"draft"}},
        {"reopen", {"pending_approval", "approved"}},
        {"approve", {"pending_approval"}},
        {"reject", {"pending_approval"}},
        {"send", {"approved"}},
        {"accept", {"sent"}},
        {"decline", {"sent"}},
        {"revise", {"sent", "declined"}},
    };
    const auto it = from.find(action);
    if (it == from.end() || !it->second.contains(status)) {
        return "invalid_status";
    }
    return std::nullopt;
}

std::string quoteLabel(int number, int version) {
    std::string label = "Q-" + std::to_string(number);
    if (version > 1) label += " v" + std::to_string(version);
    return label;
}

}  // namespace erp::core::pricing
