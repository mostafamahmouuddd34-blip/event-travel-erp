#include "core/pricing.h"

#include <gtest/gtest.h>

using namespace erp::core;
using namespace erp::core::pricing;

TEST(Pricing, CentsRoundTrip) {
    EXPECT_EQ(toCents("1234.5"), 123450);
    EXPECT_EQ(toCents("0.07"), 7);
    EXPECT_EQ(toCents("-12.05"), -1205);
    EXPECT_FALSE(toCents("12.345"));
    EXPECT_FALSE(toCents("abc"));
    EXPECT_EQ(fromCents(123450), "1234.50");
    EXPECT_EQ(fromCents(7), "0.07");
    EXPECT_EQ(fromCents(-1205), "-12.05");
    EXPECT_EQ(fromCents(0), "0.00");
}

TEST(Pricing, MulDivRoundsHalfAwayFromZero) {
    EXPECT_EQ(mulDivRound(1, 1, 2), 1);
    EXPECT_EQ(mulDivRound(-1, 1, 2), -1);
    EXPECT_EQ(mulDivRound(1049, 1, 10), 105);
    EXPECT_EQ(mulDivRound(1044, 1, 10), 104);
    // Large amounts stay exact: 10 billion dollars at 12.34%.
    EXPECT_EQ(mulDivRound(1'000'000'000'000LL, 1234, 10'000), 123'400'000'000LL);
}

TEST(Pricing, Nights) {
    EXPECT_EQ(nightsBetween("2026-03-01", "2026-03-05"), 4);
    EXPECT_EQ(nightsBetween("2028-02-28", "2028-03-01"), 2);  // leap year
    EXPECT_EQ(nightsBetween("2026-12-30", "2027-01-02"), 3);
    EXPECT_EQ(nightsBetween("2026-03-05", "2026-03-01"), 0);
    EXPECT_EQ(nightsBetween("soon", "2026-03-01"), 0);
}

TEST(Pricing, RoomsAtRisk) {
    EXPECT_EQ(roomsAtRisk(100, 20, 50), 30);
    EXPECT_EQ(roomsAtRisk(100, 20, 80), 0);
    EXPECT_EQ(roomsAtRisk(100, 20, 95), 0);
    EXPECT_EQ(roomsAtRisk(15, 10, 0), 14);  // 13.5 rounds up: the hotel counts whole rooms
    EXPECT_EQ(roomsAtRisk(40, 0, 10), 30);
    EXPECT_EQ(roomsAtRisk(40, 100, 0), 0);
}

TEST(Pricing, ListPrice) {
    EXPECT_EQ(listPrice(20000, 2000), 24000);  // 200.00 + 20%
    EXPECT_EQ(listPrice(10001, 1500), 11501);  // 100.01 + 15% = 115.0115 -> 115.01
    EXPECT_EQ(listPrice(10003, 1500), 11503);  // 115.0345 -> 115.03
    EXPECT_EQ(listPrice(0, 2000), 0);
}

TEST(Pricing, Totals) {
    // 40 rooms x 4 nights at 180 cost / 220 sell, plus 2 transfers at 50 / 80, 5% off.
    const auto t = computeTotals({{40, 4, 18000, 22000}, {2, 1, 5000, 8000}}, 500);
    EXPECT_EQ(t.costCents, 2'890'000);
    EXPECT_EQ(t.subtotalCents, 3'536'000);
    EXPECT_EQ(t.discountCents, 176'800);
    EXPECT_EQ(t.totalCents, 3'359'200);
    EXPECT_EQ(t.marginCents, 469'200);
    EXPECT_EQ(t.marginBp, 1396);  // 13.967...% rounded down

    const auto empty = computeTotals({}, 0);
    EXPECT_EQ(empty.totalCents, 0);
    EXPECT_FALSE(empty.marginBp);

    const auto loss = computeTotals({{1, 1, 10000, 9000}}, 0);
    EXPECT_EQ(loss.marginCents, -1000);
    EXPECT_EQ(loss.marginBp, -1112);  // -11.11...% rounds down, away from the floor
}

TEST(Pricing, Approvals) {
    const Rule rule{.markupBp = 2000, .floorBp = 1000, .discountLimitBp = 500};
    const auto healthy = computeTotals({{10, 2, 10000, 12000}}, 0);
    EXPECT_FALSE(approvalsNeeded(healthy, 0, rule).any());

    // A 5% discount is at the limit, not above it.
    const auto atLimit = computeTotals({{10, 2, 10000, 12000}}, 500);
    EXPECT_FALSE(approvalsNeeded(atLimit, 500, rule).discount);

    // 6% off 120.00 is 112.80 on a cost of 100.00: margin 11.35%, above the floor.
    const auto bigDiscount = computeTotals({{10, 2, 10000, 12000}}, 600);
    const auto needs = approvalsNeeded(bigDiscount, 600, rule);
    EXPECT_TRUE(needs.discount);
    EXPECT_FALSE(needs.floor);

    // 8% off is 110.40: margin 9.42%, so both approvals are needed.
    const auto both = computeTotals({{10, 2, 10000, 12000}}, 800);
    EXPECT_TRUE(approvalsNeeded(both, 800, rule).discount);
    EXPECT_TRUE(approvalsNeeded(both, 800, rule).floor);
}

TEST(Pricing, FloorIsExact) {
    const Rule rule{.markupBp = 2000, .floorBp = 1000, .discountLimitBp = 500};
    // Sell 111.11 on a cost of 100.00: margin 9.999% must not pass a 10% floor.
    const auto justBelow = computeTotals({{1, 1, 10000, 11111}}, 0);
    EXPECT_TRUE(approvalsNeeded(justBelow, 0, rule).floor);
    // Sell 111.12: margin 10.007%, passes.
    const auto justAbove = computeTotals({{1, 1, 10000, 11112}}, 0);
    EXPECT_FALSE(approvalsNeeded(justAbove, 0, rule).floor);
    // Giving it away while it costs something is below any floor.
    const auto free = computeTotals({{1, 1, 10000, 0}}, 0);
    EXPECT_TRUE(approvalsNeeded(free, 0, rule).floor);
    // A 100% discount on a free item costs nothing and needs only the discount approval.
    const auto gift = computeTotals({{1, 1, 0, 5000}}, 10'000);
    const auto needs = approvalsNeeded(gift, 10'000, rule);
    EXPECT_TRUE(needs.discount);
    EXPECT_FALSE(needs.floor);
}

TEST(Pricing, MarginBand) {
    EXPECT_EQ(marginBand(computeTotals({}, 0), 1000), "none");
    EXPECT_EQ(marginBand(computeTotals({{1, 1, 10000, 10500}}, 0), 1000), "below_floor");
    EXPECT_EQ(marginBand(computeTotals({{1, 1, 10000, 11500}}, 0), 1000), "low");
    EXPECT_EQ(marginBand(computeTotals({{1, 1, 10000, 13000}}, 0), 1000), "healthy");
    EXPECT_EQ(marginBand(computeTotals({{1, 1, 10000, 0}}, 0), 1000), "below_floor");
}

TEST(Pricing, QuoteActions) {
    EXPECT_FALSE(checkQuoteAction("draft", "edit"));
    EXPECT_FALSE(checkQuoteAction("draft", "submit"));
    EXPECT_EQ(checkQuoteAction("sent", "edit"), "invalid_status");
    EXPECT_EQ(checkQuoteAction("approved", "edit"), "invalid_status");
    EXPECT_FALSE(checkQuoteAction("approved", "reopen"));
    EXPECT_FALSE(checkQuoteAction("pending_approval", "approve"));
    EXPECT_EQ(checkQuoteAction("draft", "approve"), "invalid_status");
    EXPECT_EQ(checkQuoteAction("pending_approval", "send"), "invalid_status");
    EXPECT_FALSE(checkQuoteAction("approved", "send"));
    EXPECT_FALSE(checkQuoteAction("sent", "accept"));
    EXPECT_EQ(checkQuoteAction("accepted", "decline"), "invalid_status");
    EXPECT_FALSE(checkQuoteAction("declined", "revise"));
    EXPECT_EQ(checkQuoteAction("accepted", "revise"), "invalid_status");
    EXPECT_EQ(checkQuoteAction("draft", "fly"), "invalid_status");
}

TEST(Pricing, QuoteLabel) {
    EXPECT_EQ(quoteLabel(1042, 1), "Q-1042");
    EXPECT_EQ(quoteLabel(1042, 3), "Q-1042 v3");
}

TEST(Pricing, FieldLists) {
    auto block = normalizeFields(
        Json::Value(Json::objectValue), roomBlockFields(), true);
    ASSERT_TRUE(block.error);
    EXPECT_EQ(block.error->code, "missing_field");

    Json::Value line;
    line["kind"] = "transfer";
    line["quantity"] = 0;
    auto bad = normalizeFields(line, quoteLineFields(), true);
    ASSERT_TRUE(bad.error);
    EXPECT_EQ(bad.error->field, "quantity");

    Json::Value hotel;
    hotel["name"] = "Harbour View";
    hotel["city"] = "Dubai";
    hotel["country"] = "ae";
    hotel["stars"] = 6;
    auto stars = normalizeFields(hotel, hotelFields(), true);
    ASSERT_TRUE(stars.error);
    EXPECT_EQ(stars.error->field, "stars");
    hotel["stars"] = 4;
    auto ok = normalizeFields(hotel, hotelFields(), true);
    EXPECT_FALSE(ok.error);
    EXPECT_EQ(ok.values["country"].asString(), "AE");
}
