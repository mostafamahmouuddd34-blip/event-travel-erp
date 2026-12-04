#pragma once

#include "core/fields.h"
#include "core/permissions.h"

#include <optional>
#include <string>
#include <vector>

// Hotel sourcing, pricing and quotes: field lists and the money rules, with no web or database
// dependency so they can be unit-tested. Amounts are integer cents; percentages are integer
// basis points (1% = 100 bp), so no rounding happens in floating point.
namespace erp::core::pricing {

// ---- Field lists ------------------------------------------------------------------------
const std::vector<FieldSpec> &hotelFields();
const std::vector<FieldSpec> &roomBlockFields();
const std::vector<FieldSpec> &priceRuleFields();
const std::vector<FieldSpec> &quoteFields();
const std::vector<FieldSpec> &quoteLineFields();

const std::vector<std::string> &blockStatuses();
const std::vector<std::string> &quoteStatuses();
const std::vector<std::string> &lineKinds();

// ---- Money ------------------------------------------------------------------------------
// "1234.50" -> 123450. Accepts what normalizeMoney accepts; nothing for anything else.
std::optional<long long> toCents(const std::string &amount);
// 123450 -> "1234.50"; negative amounts keep their sign ("-12.05").
std::string fromCents(long long cents);

// Rounds a * b / c half away from zero. c must be positive.
long long mulDivRound(long long a, long long b, long long c);

// ---- Room blocks ------------------------------------------------------------------------
int nightsBetween(const std::string &checkIn, const std::string &checkOut);  // 0 when invalid

// Rooms that must still be sold to stay inside the attrition allowance. With 100 rooms and
// 20% attrition the agency must sell 80: at 50 sold, 30 rooms are at risk.
int roomsAtRisk(int rooms, int attritionPct, int sold);

// List price per room night: cost plus markup, half-up to the cent.
long long listPrice(long long costCents, int markupBp);

// ---- Quotes -----------------------------------------------------------------------------
struct Line {
    int quantity = 0;
    int nights = 1;
    long long unitCostCents = 0;
    long long unitPriceCents = 0;
};

struct Totals {
    long long costCents = 0;
    long long subtotalCents = 0;  // before discount
    long long discountCents = 0;
    long long totalCents = 0;     // what the client pays
    long long marginCents = 0;    // total - cost; negative when sold below cost
    // Margin as a share of the total, in basis points, rounded down; nothing when total is 0.
    std::optional<int> marginBp;
};

Totals computeTotals(const std::vector<Line> &lines, int discountBp);

struct Rule {
    int markupBp = 2000;
    int floorBp = 1000;
    int discountLimitBp = 500;
};

struct ApprovalNeeds {
    bool discount = false;  // discount above the limit: a manager with pricing.discount.approve
    bool floor = false;     // margin below the floor: pricing.floor.approve (finance)
    bool any() const { return discount || floor; }
};

ApprovalNeeds approvalsNeeded(const Totals &totals, int discountBp, const Rule &rule);

// What sales see in place of the cost: "below_floor", "low" (within 5 points of the floor)
// or "healthy". "none" when there is nothing to price yet.
std::string marginBand(const Totals &totals, int floorBp);

// Quote actions and the statuses they start from. Returns an error code ("invalid_status")
// or nothing when the action is allowed from `status`.
//   submit: draft            reopen: pending_approval, approved
//   approve/reject: pending_approval
//   send: approved           accept/decline: sent
//   revise: sent, declined (makes a new draft version)
//   edit (header or lines): draft
std::optional<std::string> checkQuoteAction(const std::string &status, const std::string &action);

// "Q-1042" or "Q-1042 v2".
std::string quoteLabel(int number, int version);

}  // namespace erp::core::pricing
