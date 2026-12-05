#pragma once

#include "core/fields.h"

#include <optional>
#include <string>
#include <vector>

// Booking operations: field lists and rules for bookings, the rooms taken from each block and
// the rooming list, with no web or database dependency so they can be unit-tested.
namespace erp::core::bookings {

// ---- Field lists ------------------------------------------------------------------------
// assignee_id, notes, payment_status, amount_paid, guests_expected, special_requests
const std::vector<FieldSpec> &bookingFields();
const std::vector<FieldSpec> &bookingRoomFields();  // rooms, occupancy, confirmation_no
const std::vector<FieldSpec> &guestFields();        // name, contact, room, dates, requests

const std::vector<std::string> &bookingStatuses();
const std::vector<std::string> &paymentStatuses();  // unpaid, deposit, paid, refunded

// Sales creates a booking once the client has accepted the quote and paid something.
// Returns "quote_not_accepted" or "payment_required", or nothing when it may be created.
std::optional<std::string> checkCanCreateBooking(const std::string &quoteStatus, const std::string &paymentStatus,
                                                 const std::string &amountPaid);

// Booking actions and the statuses they start from. Returns "invalid_status", or nothing
// when the action is allowed from `status`.
//   edit (payment, rooms, guests, assignee, notes): pending, processing, confirmed
//   start (the booking team picks it up): pending
//   confirm: processing         reopen: confirmed
//   complete: confirmed         cancel: pending, processing, confirmed
std::optional<std::string> checkBookingAction(const std::string &status, const std::string &action);

// "B-2001".
std::string bookingLabel(int number);

// The date the hotel needs the names by: the block's release date when there is one, else two
// weeks before check-in. Empty when check-in is not a valid date.
std::string roomingDue(const std::string &checkIn, const std::string &releaseDate);

// `days` added to a YYYY-MM-DD date (negative goes back). Empty when the date is invalid.
std::string addDays(const std::string &date, int days);

// One block's rooms in a booking, as far as confirming the booking cares.
struct RoomState {
    int rooms = 0;          // rooms booked; 0 means all given back
    int namedRooms = 0;     // rooms with at least one guest in them
    bool confirmed = false; // the hotel's confirmation number is recorded
};

// Why a booking cannot be confirmed yet, or nothing when it can: every room the booking still
// holds is confirmed by the hotel ("rooms_unconfirmed") and has a guest ("names_missing").
// A booking of services only, with no rooms, can always be confirmed.
std::optional<std::string> confirmBlocker(const std::vector<RoomState> &rooms);

// Seats for unassigned guests: each set of rooms in order, each room filled up to its occupancy
// before the next. `taken[i]` is how many guests room i + 1 already has. Returns one seat per
// guest while there is space, so fewer seats than guests means the rooms are full.
struct RoomFill {
    int rooms = 0;
    int occupancy = 2;
    std::vector<int> taken;
};
struct Seat {
    std::size_t set = 0;  // index into the RoomFill list
    int roomNo = 1;
    bool operator==(const Seat &) const = default;
};
std::vector<Seat> planSeats(const std::vector<RoomFill> &rooms, std::size_t guests);

// A guest's stay must fall within the block's dates and last at least a night. Empty arrival
// or departure means the block's own date. Returns "invalid_dates" or nothing.
std::optional<std::string> checkStay(const std::string &arrival, const std::string &departure,
                                     const std::string &checkIn, const std::string &checkOut);

// One field of a CSV row (RFC 4180): quoted when it holds a comma, quote or line break, with
// quotes doubled. A value that a spreadsheet would run as a formula (starting with = + - @,
// tab or carriage return) is prefixed with an apostrophe so it stays text.
std::string csvField(const std::string &value);

// Splits a pasted rooming list (from a spreadsheet: one guest per line, columns separated by
// tabs, or by commas when a line has no tab) into trimmed cells. Blank lines are skipped and
// a CSV-style quoted cell may hold the separator.
std::vector<std::vector<std::string>> splitPastedRows(const std::string &text);

}  // namespace erp::core::bookings
