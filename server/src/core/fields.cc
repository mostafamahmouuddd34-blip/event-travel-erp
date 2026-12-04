#include "core/fields.h"

#include "core/validation.h"

#include <algorithm>
#include <cctype>

namespace erp::core {
namespace {

bool allDigits(const std::string &s, std::size_t from, std::size_t len) {
    if (from + len > s.size()) {
        return false;
    }
    return std::all_of(s.begin() + static_cast<long>(from), s.begin() + static_cast<long>(from + len),
                       [](unsigned char c) { return std::isdigit(c); });
}

int toInt(const std::string &s, std::size_t from, std::size_t len) {
    return std::stoi(s.substr(from, len));
}

std::string upper(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return value;
}

bool isLetters(const std::string &value, std::size_t len) {
    return value.size() == len && std::all_of(value.begin(), value.end(), [](unsigned char c) {
               return c >= 'A' && c <= 'Z';
           });
}

bool hasControlChars(const std::string &value, bool allowNewlines) {
    return std::any_of(value.begin(), value.end(), [&](unsigned char c) {
        if (allowNewlines && (c == '\n' || c == '\r' || c == '\t')) {
            return false;
        }
        return c < 0x20 || c == 0x7f;
    });
}

// Counts characters rather than bytes, so Arabic text gets the same limit as English.
std::size_t utf8Length(const std::string &value) {
    return static_cast<std::size_t>(std::count_if(
        value.begin(), value.end(), [](unsigned char c) { return (c & 0xC0) != 0x80; }));
}

FieldError invalid(const FieldSpec &spec, const std::string &why) {
    return {"invalid_field", spec.name, spec.name + " " + why};
}

// Converts one present, non-empty value. Returns the cleaned JSON value or an error.
std::optional<FieldError> convert(const FieldSpec &spec, const Json::Value &raw, Json::Value &out) {
    switch (spec.type) {
    case FieldType::Bool:
        if (!raw.isBool()) {
            return invalid(spec, "must be true or false");
        }
        out = raw.asBool();
        return std::nullopt;

    case FieldType::Integer: {
        long long n = 0;
        if (raw.isIntegral()) {
            n = raw.asInt64();
        } else if (raw.isString() && !raw.asString().empty() && raw.asString().size() < 16 &&
                   allDigits(raw.asString(), 0, raw.asString().size())) {
            n = std::stoll(raw.asString());
        } else {
            return invalid(spec, "must be a whole number");
        }
        if (n < spec.minInt || n > spec.maxInt) {
            return invalid(spec, "is out of range");
        }
        out = Json::Int64(n);
        return std::nullopt;
    }

    case FieldType::Money: {
        std::string text;
        if (raw.isString()) {
            text = trim(raw.asString());
        } else if (raw.isIntegral()) {
            text = std::to_string(raw.asInt64());
        } else if (raw.isDouble()) {
            // Accept JSON numbers but round to cents through text, never through binary floats.
            Json::StreamWriterBuilder b;
            b["precision"] = 15;
            text = Json::writeString(b, raw);
        } else {
            return invalid(spec, "must be an amount");
        }
        auto money = normalizeMoney(text);
        if (!money) {
            return invalid(spec, "must be a non-negative amount with at most 2 decimals");
        }
        out = *money;
        return std::nullopt;
    }

    default:
        break;
    }

    if (!raw.isString()) {
        return invalid(spec, "must be text");
    }
    std::string value = trim(raw.asString());
    const bool multiLine = spec.type == FieldType::LongText;
    if (hasControlChars(value, multiLine)) {
        return invalid(spec, "contains control characters");
    }
    const std::size_t limit = multiLine ? std::max<std::size_t>(spec.maxLength, 10'000) : spec.maxLength;
    if (utf8Length(value) > limit) {
        return FieldError{"too_long", spec.name, spec.name + " is too long"};
    }

    switch (spec.type) {
    case FieldType::Email:
        value = toLower(value);
        if (!isPlausibleEmail(value)) {
            return FieldError{"invalid_email", spec.name, spec.name + " is not a valid email"};
        }
        break;
    case FieldType::Url: {
        const std::string lower = toLower(value);
        if (lower.rfind("https://", 0) != 0 && lower.rfind("http://", 0) != 0) {
            value = "https://" + value;
        }
        if (value.find(' ') != std::string::npos || value.find('.') == std::string::npos) {
            return invalid(spec, "must be a web address");
        }
        break;
    }
    case FieldType::Phone:
        if (!std::all_of(value.begin(), value.end(), [](unsigned char c) {
                return std::isdigit(c) || c == ' ' || c == '+' || c == '(' || c == ')' ||
                       c == '-' || c == '.';
            }) ||
            std::count_if(value.begin(), value.end(), [](unsigned char c) { return std::isdigit(c); }) < 5) {
            return invalid(spec, "must be a phone number");
        }
        break;
    case FieldType::Country:
        value = upper(value);
        if (!isLetters(value, 2)) {
            return invalid(spec, "must be a two-letter country code");
        }
        break;
    case FieldType::Currency:
        value = upper(value);
        if (!isLetters(value, 3)) {
            return invalid(spec, "must be a three-letter currency code");
        }
        break;
    case FieldType::Date:
        if (!isIsoDate(value)) {
            return invalid(spec, "must be a date (YYYY-MM-DD)");
        }
        break;
    case FieldType::DateTime:
        if (!isIsoDateTime(value)) {
            return invalid(spec, "must be a date and time with time zone");
        }
        break;
    case FieldType::Uuid:
        value = toLower(value);
        if (!isUuid(value)) {
            return invalid(spec, "must be a record id");
        }
        break;
    case FieldType::Enum:
        if (std::find(spec.options.begin(), spec.options.end(), value) == spec.options.end()) {
            return invalid(spec, "has an unknown value");
        }
        break;
    default:
        break;
    }
    out = value;
    return std::nullopt;
}

}  // namespace

bool isIsoDate(const std::string &value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-' || !allDigits(value, 0, 4) ||
        !allDigits(value, 5, 2) || !allDigits(value, 8, 2)) {
        return false;
    }
    const int year = toInt(value, 0, 4);
    const int month = toInt(value, 5, 2);
    const int day = toInt(value, 8, 2);
    if (year < 1900 || year > 2200 || month < 1 || month > 12 || day < 1) {
        return false;
    }
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    const int maxDay = (month == 2 && leap) ? 29 : kDays[month - 1];
    return day <= maxDay;
}

bool isIsoDateTime(const std::string &value) {
    // YYYY-MM-DDTHH:MM[:SS[.fff]] followed by Z or ±HH:MM
    if (value.size() < 17 || !isIsoDate(value.substr(0, 10)) || (value[10] != 'T' && value[10] != ' ')) {
        return false;
    }
    if (!allDigits(value, 11, 2) || value[13] != ':' || !allDigits(value, 14, 2) ||
        toInt(value, 11, 2) > 23 || toInt(value, 14, 2) > 59) {
        return false;
    }
    std::size_t pos = 16;
    if (pos < value.size() && value[pos] == ':') {
        if (!allDigits(value, pos + 1, 2) || toInt(value, pos + 1, 2) > 59) {
            return false;
        }
        pos += 3;
        if (pos < value.size() && value[pos] == '.') {
            ++pos;
            const std::size_t start = pos;
            while (pos < value.size() && std::isdigit(static_cast<unsigned char>(value[pos]))) {
                ++pos;
            }
            if (pos == start || pos - start > 6) {
                return false;
            }
        }
    }
    const std::string zone = value.substr(pos);
    if (zone == "Z") {
        return true;
    }
    return zone.size() == 6 && (zone[0] == '+' || zone[0] == '-') && allDigits(zone, 1, 2) &&
           zone[3] == ':' && allDigits(zone, 4, 2);
}

std::optional<std::string> normalizeMoney(const std::string &value) {
    if (value.empty() || value.size() > 20) {
        return std::nullopt;
    }
    const auto dot = value.find('.');
    const std::string whole = value.substr(0, dot);
    std::string cents = dot == std::string::npos ? "" : value.substr(dot + 1);
    // Trailing zeros beyond cents (e.g. "12.500" from a JSON number) carry no value.
    while (cents.size() > 2 && cents.back() == '0') {
        cents.pop_back();
    }
    if (whole.empty() || whole.size() > 12 || !allDigits(whole, 0, whole.size()) || cents.size() > 2 ||
        !allDigits(cents, 0, cents.size()) || (dot != std::string::npos && value.size() == dot + 1)) {
        return std::nullopt;
    }
    const auto firstNonZero = whole.find_first_not_of('0');
    const std::string intPart = firstNonZero == std::string::npos ? "0" : whole.substr(firstNonZero);
    while (cents.size() < 2) {
        cents += '0';
    }
    return intPart + "." + cents;
}

NormalizedFields normalizeFields(const Json::Value &input, const std::vector<FieldSpec> &specs,
                                 bool creating) {
    NormalizedFields result;
    if (!input.isObject()) {
        result.error = FieldError{"invalid_json", "", "Request body must be a JSON object"};
        return result;
    }
    for (const auto &spec : specs) {
        const bool present = input.isMember(spec.name);
        const Json::Value &raw = present ? input[spec.name] : Json::Value::nullSingleton();
        const bool empty = raw.isNull() || (raw.isString() && trim(raw.asString()).empty());

        if (empty) {
            if (spec.required && (creating || present)) {
                result.error = FieldError{"missing_field", spec.name, spec.name + " is required"};
                return result;
            }
            if (present) {
                result.values[spec.name] = Json::Value(Json::nullValue);
            }
            continue;
        }
        Json::Value cleaned;
        if (auto error = convert(spec, raw, cleaned)) {
            result.error = error;
            return result;
        }
        result.values[spec.name] = cleaned;
    }
    return result;
}

}  // namespace erp::core
