#include "core/bookings.h"
#include "core/fields.h"

#include <gtest/gtest.h>

using namespace erp::core;
using namespace erp::core::bookings;

TEST(Bookings, ActionsFollowTheStatus) {
    EXPECT_FALSE(checkBookingAction("pending", "edit"));
    EXPECT_FALSE(checkBookingAction("processing", "edit"));
    EXPECT_FALSE(checkBookingAction("confirmed", "edit"));
    EXPECT_EQ(checkBookingAction("cancelled", "edit"), "invalid_status");
    EXPECT_EQ(checkBookingAction("completed", "edit"), "invalid_status");
    EXPECT_FALSE(checkBookingAction("pending", "start"));
    EXPECT_EQ(checkBookingAction("processing", "start"), "invalid_status");
    EXPECT_EQ(checkBookingAction("pending", "confirm"), "invalid_status");
    EXPECT_FALSE(checkBookingAction("processing", "confirm"));
    EXPECT_EQ(checkBookingAction("confirmed", "confirm"), "invalid_status");
    EXPECT_FALSE(checkBookingAction("confirmed", "reopen"));
    EXPECT_FALSE(checkBookingAction("confirmed", "complete"));
    EXPECT_EQ(checkBookingAction("processing", "complete"), "invalid_status");
    EXPECT_FALSE(checkBookingAction("pending", "cancel"));
    EXPECT_FALSE(checkBookingAction("processing", "cancel"));
    EXPECT_FALSE(checkBookingAction("confirmed", "cancel"));
    EXPECT_EQ(checkBookingAction("cancelled", "cancel"), "invalid_status");
    EXPECT_EQ(checkBookingAction("processing", "explode"), "invalid_status");
}

TEST(Bookings, SalesCreatesABookingOnceTheClientHasPaid) {
    EXPECT_FALSE(checkCanCreateBooking("accepted", "deposit", "500"));
    EXPECT_FALSE(checkCanCreateBooking("accepted", "paid", "1200.50"));
    EXPECT_EQ(checkCanCreateBooking("sent", "paid", "1200"), "quote_not_accepted");
    EXPECT_EQ(checkCanCreateBooking("accepted", "unpaid", "100"), "payment_required");
    EXPECT_EQ(checkCanCreateBooking("accepted", "refunded", "100"), "payment_required");
    EXPECT_EQ(checkCanCreateBooking("accepted", "paid", "0"), "payment_required");
    EXPECT_EQ(checkCanCreateBooking("accepted", "paid", "abc"), "payment_required");
}

TEST(Bookings, Label) { EXPECT_EQ(bookingLabel(2001), "B-2001"); }

TEST(Bookings, AddDaysCrossesMonthsAndLeapDays) {
    EXPECT_EQ(addDays("2027-03-01", -1), "2027-02-28");
    EXPECT_EQ(addDays("2028-03-01", -1), "2028-02-29");
    EXPECT_EQ(addDays("2026-12-25", 14), "2027-01-08");
    EXPECT_EQ(addDays("not-a-date", 1), "");
}

TEST(Bookings, RoomingDueIsTheReleaseDateElseTwoWeeksBefore) {
    EXPECT_EQ(roomingDue("2027-02-17", "2027-01-20"), "2027-01-20");
    EXPECT_EQ(roomingDue("2027-02-17", ""), "2027-02-03");
    EXPECT_EQ(roomingDue("", "2027-01-20"), "");
}

TEST(Bookings, ConfirmNeedsHotelConfirmationThenNames) {
    EXPECT_FALSE(confirmBlocker({}));
    EXPECT_EQ(confirmBlocker({{.rooms = 10, .namedRooms = 10, .confirmed = false}}), "rooms_unconfirmed");
    EXPECT_EQ(confirmBlocker({{.rooms = 10, .namedRooms = 9, .confirmed = true}}), "names_missing");
    EXPECT_FALSE(confirmBlocker({{.rooms = 10, .namedRooms = 10, .confirmed = true}}));
    // Rooms all given back do not hold the booking up.
    EXPECT_FALSE(confirmBlocker({{.rooms = 10, .namedRooms = 10, .confirmed = true},
                                 {.rooms = 0, .namedRooms = 0, .confirmed = false}}));
    // A missing confirmation is reported before missing names.
    EXPECT_EQ(confirmBlocker({{.rooms = 5, .namedRooms = 0, .confirmed = true},
                              {.rooms = 5, .namedRooms = 5, .confirmed = false}}), "rooms_unconfirmed");
}

TEST(Bookings, StayStaysInsideTheBlock) {
    const std::string in = "2027-02-17", out = "2027-02-20";
    EXPECT_FALSE(checkStay("", "", in, out));
    EXPECT_FALSE(checkStay("2027-02-18", "", in, out));
    EXPECT_FALSE(checkStay("", "2027-02-19", in, out));
    EXPECT_EQ(checkStay("2027-02-16", "", in, out), "invalid_dates");
    EXPECT_EQ(checkStay("", "2027-02-21", in, out), "invalid_dates");
    EXPECT_EQ(checkStay("2027-02-19", "2027-02-19", in, out), "invalid_dates");
    EXPECT_EQ(checkStay("2027-02-19", "2027-02-18", in, out), "invalid_dates");
}

TEST(Bookings, CsvFieldsAreQuotedAndCannotRunFormulas) {
    EXPECT_EQ(csvField("Omar Farouk"), "Omar Farouk");
    EXPECT_EQ(csvField("Kamal, Nadia"), "\"Kamal, Nadia\"");
    EXPECT_EQ(csvField("say \"hi\""), "\"say \"\"hi\"\"\"");
    EXPECT_EQ(csvField("line\nbreak"), "\"line\nbreak\"");
    EXPECT_EQ(csvField("=HYPERLINK(\"x\")"), "\"'=HYPERLINK(\"\"x\"\")\"");
    EXPECT_EQ(csvField("+201001234567"), "'+201001234567");
    EXPECT_EQ(csvField("@SUM(A1)"), "'@SUM(A1)");
    EXPECT_EQ(csvField(""), "");
    EXPECT_EQ(csvField("عمر فاروق"), "عمر فاروق");
}

TEST(Bookings, PastedRowsSplitOnTabsOrCommas) {
    const auto rows = splitPastedRows("Omar Farouk\tomar@example.com\t+20 100\r\n\n  \nLina Haddad, lina@example.com\n\"Kamal, Nadia\",n@example.com\n");
    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows[0], (std::vector<std::string>{"Omar Farouk", "omar@example.com", "+20 100"}));
    EXPECT_EQ(rows[1], (std::vector<std::string>{"Lina Haddad", "lina@example.com"}));
    EXPECT_EQ(rows[2], (std::vector<std::string>{"Kamal, Nadia", "n@example.com"}));
    EXPECT_TRUE(splitPastedRows("").empty());
    EXPECT_EQ(splitPastedRows("Solo").size(), 1u);
}

TEST(Bookings, GuestFieldsValidate) {
    Json::Value in;
    in["full_name"] = "  Omar Farouk ";
    in["email"] = "Omar@Example.com";
    in["nationality"] = "eg";
    auto out = normalizeFields(in, guestFields(), true);
    ASSERT_FALSE(out.error);
    EXPECT_EQ(out.values["full_name"].asString(), "Omar Farouk");
    EXPECT_EQ(out.values["email"].asString(), "omar@example.com");
    EXPECT_EQ(out.values["nationality"].asString(), "EG");
    Json::Value missing;
    missing["email"] = "a@b.co";
    EXPECT_TRUE(normalizeFields(missing, guestFields(), true).error);
    Json::Value badRoom;
    badRoom["occupancy"] = 5;
    EXPECT_TRUE(normalizeFields(badRoom, bookingRoomFields(), false).error);
}

TEST(Bookings, SeatsFillEachRoomUpToItsOccupancy) {
    // Two doubles, the first already half full; then one single.
    const std::vector<RoomFill> rooms = {{.rooms = 2, .occupancy = 2, .taken = {1}}, {.rooms = 1, .occupancy = 1, .taken = {}}};
    const auto seats = planSeats(rooms, 10);
    ASSERT_EQ(seats.size(), 4u);  // 1 + 2 + 1 free places
    EXPECT_EQ(seats[0], (Seat{0, 1}));
    EXPECT_EQ(seats[1], (Seat{0, 2}));
    EXPECT_EQ(seats[2], (Seat{0, 2}));
    EXPECT_EQ(seats[3], (Seat{1, 1}));
    EXPECT_EQ(planSeats(rooms, 2).size(), 2u);
    EXPECT_TRUE(planSeats({{.rooms = 0, .occupancy = 2, .taken = {}}}, 3).empty());
}
