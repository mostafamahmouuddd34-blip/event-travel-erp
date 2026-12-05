#include "core/bookings.h"

#include "core/fields.h"
#include "core/validation.h"

#include <chrono>
#include <cstdio>
#include <map>
#include <set>

namespace erp::core::bookings {

using T = FieldType;

const std::vector<std::string> &bookingStatuses() {
    static const std::vector<std::string> v = {"pending", "processing", "confirmed", "completed", "cancelled"};
    return v;
}

const std::vector<std::string> &paymentStatuses() {
    static const std::vector<std::string> v = {"unpaid", "deposit", "paid", "refunded"};
    return v;
}

std::optional<std::string> checkCanCreateBooking(const std::string &quoteStatus, const std::string &paymentStatus,
                                                 const std::string &amountPaid) {
    if (quoteStatus != "accepted") {
        return "quote_not_accepted";
    }
    if (paymentStatus != "deposit" && paymentStatus != "paid") {
        return "payment_required";
    }
    const auto amount = normalizeMoney(amountPaid);
    if (!amount || *amount == "0.00") {
        return "payment_required";
    }
    return std::nullopt;
}

const std::vector<FieldSpec> &bookingFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "assignee_id", .type = T::Uuid},
        {.name = "notes", .type = T::LongText},
        {.name = "payment_status", .type = T::Enum, .options = paymentStatuses()},
        {.name = "amount_paid", .type = T::Money},
        {.name = "guests_expected", .type = T::Integer, .minInt = 1, .maxInt = 100'000},
        {.name = "special_requests", .type = T::LongText},
    };
    return v;
}

const std::vector<FieldSpec> &bookingRoomFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "rooms", .type = T::Integer, .minInt = 0, .maxInt = 10'000},
        {.name = "occupancy", .type = T::Integer, .minInt = 1, .maxInt = 4},
        {.name = "confirmation_no", .type = T::Text, .maxLength = 100},
    };
    return v;
}

const std::vector<FieldSpec> &guestFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "full_name", .type = T::Text, .required = true, .maxLength = 200},
        {.name = "email", .type = T::Email},
        {.name = "phone", .type = T::Phone, .maxLength = 40},
        {.name = "nationality", .type = T::Country},
        {.name = "booking_room_id", .type = T::Uuid},
        {.name = "room_no", .type = T::Integer, .minInt = 1, .maxInt = 10'000},
        {.name = "arrival", .type = T::Date},
        {.name = "departure", .type = T::Date},
        {.name = "requests", .type = T::Text, .maxLength = 1000},
    };
    return v;
}

std::optional<std::string> checkBookingAction(const std::string &status, const std::string &action) {
    static const std::map<std::string, std::set<std::string>> from = {
        {"edit", {"pending", "processing", "confirmed"}},
        {"start", {"pending"}},
        {"confirm", {"processing"}},
        {"reopen", {"confirmed"}},
        {"complete", {"confirmed"}},
        {"cancel", {"pending", "processing", "confirmed"}},
    };
    const auto it = from.find(action);
    if (it == from.end() || !it->second.contains(status)) {
        return "invalid_status";
    }
    return std::nullopt;
}

std::string bookingLabel(int number) { return "B-" + std::to_string(number); }

std::string addDays(const std::string &date, int days) {
    if (!isIsoDate(date)) {
        return {};
    }
    using namespace std::chrono;
    const year_month_day ymd{year{std::stoi(date.substr(0, 4))},
                             month{static_cast<unsigned>(std::stoi(date.substr(5, 2)))},
                             day{static_cast<unsigned>(std::stoi(date.substr(8, 2)))}};
    const year_month_day out{sys_days{ymd} + std::chrono::days{days}};
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d-%02u-%02u", static_cast<int>(out.year()),
                  static_cast<unsigned>(out.month()), static_cast<unsigned>(out.day()));
    return buf;
}

std::string roomingDue(const std::string &checkIn, const std::string &releaseDate) {
    if (!isIsoDate(checkIn)) {
        return {};
    }
    if (isIsoDate(releaseDate)) {
        return releaseDate;
    }
    return addDays(checkIn, -14);
}

std::optional<std::string> confirmBlocker(const std::vector<RoomState> &rooms) {
    bool unconfirmed = false;
    bool unnamed = false;
    for (const auto &r : rooms) {
        if (r.rooms <= 0) continue;
        if (!r.confirmed) unconfirmed = true;
        if (r.namedRooms < r.rooms) unnamed = true;
    }
    if (unconfirmed) return "rooms_unconfirmed";
    if (unnamed) return "names_missing";
    return std::nullopt;
}

std::vector<Seat> planSeats(const std::vector<RoomFill> &rooms, std::size_t guests) {
    std::vector<Seat> seats;
    for (std::size_t set = 0; set < rooms.size() && seats.size() < guests; ++set) {
        const auto &r = rooms[set];
        for (int no = 1; no <= r.rooms && seats.size() < guests; ++no) {
            const std::size_t i = static_cast<std::size_t>(no - 1);
            int free = r.occupancy - (i < r.taken.size() ? r.taken[i] : 0);
            while (free-- > 0 && seats.size() < guests) seats.push_back({set, no});
        }
    }
    return seats;
}

std::optional<std::string> checkStay(const std::string &arrival, const std::string &departure,
                                     const std::string &checkIn, const std::string &checkOut) {
    const std::string a = arrival.empty() ? checkIn : arrival;
    const std::string d = departure.empty() ? checkOut : departure;
    // ISO dates compare correctly as text.
    if (!isIsoDate(a) || !isIsoDate(d) || a < checkIn || d > checkOut || d <= a) {
        return "invalid_dates";
    }
    return std::nullopt;
}

std::string csvField(const std::string &value) {
    std::string v = value;
    if (!v.empty() && (v[0] == '=' || v[0] == '+' || v[0] == '-' || v[0] == '@' || v[0] == '\t' || v[0] == '\r')) {
        v.insert(v.begin(), '\'');
    }
    if (v.find_first_of(",\"\r\n") == std::string::npos) {
        return v;
    }
    std::string out = "\"";
    for (char c : v) {
        if (c == '"') out += '"';
        out += c;
    }
    out += '"';
    return out;
}

std::vector<std::vector<std::string>> splitPastedRows(const std::string &text) {
    std::vector<std::vector<std::string>> rows;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        start = end + 1;
        if (trim(line).empty()) continue;

        const char sep = line.find('\t') != std::string::npos ? '\t' : ',';
        std::vector<std::string> cells;
        std::string cell;
        bool quoted = false;
        for (std::size_t i = 0; i < line.size(); ++i) {
            const char c = line[i];
            if (quoted) {
                if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
                    cell += '"';
                    ++i;
                } else if (c == '"') {
                    quoted = false;
                } else {
                    cell += c;
                }
            } else if (c == '"' && trim(cell).empty()) {
                cell.clear();
                quoted = true;
            } else if (c == sep) {
                cells.push_back(trim(cell));
                cell.clear();
            } else {
                cell += c;
            }
        }
        cells.push_back(trim(cell));
        rows.push_back(std::move(cells));
    }
    return rows;
}

}  // namespace erp::core::bookings
