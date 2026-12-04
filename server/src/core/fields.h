#pragma once

#include <json/json.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace erp::core {

// Declarative input validation for business records. Each module lists its editable fields
// once; create and update both run through normalizeFields, so the rules cannot drift apart.
enum class FieldType {
    Text,      // single line, trimmed, maxLength
    LongText,  // multi-line notes, up to 10,000 characters
    Email,     // lower-cased, must look like an address
    Url,       // http(s) only
    Phone,     // digits, spaces and + ( ) - . only
    Country,   // ISO 3166-1 alpha-2, upper-cased
    Currency,  // ISO 4217, upper-cased
    Date,      // YYYY-MM-DD, a real calendar date
    DateTime,  // ISO 8601 with time zone, e.g. 2026-03-01T09:00:00Z
    Integer,   // whole number within [minInt, maxInt]
    Money,     // non-negative amount with at most 2 decimals, normalised to "1234.50"
    Uuid,      // record id
    Enum,      // one of `options`
    Bool,
};

struct FieldSpec {
    std::string name;
    FieldType type = FieldType::Text;
    bool required = false;  // must be present and non-empty when creating; never cleared
    std::vector<std::string> options = {};
    std::size_t maxLength = 200;
    long long minInt = 0;
    long long maxInt = 1'000'000'000;
};

struct FieldError {
    std::string code;   // stable error code, e.g. "missing_field", "invalid_field"
    std::string field;  // the offending field
    std::string message;
};

struct NormalizedFields {
    Json::Value values = Json::Value(Json::objectValue);  // only known fields that were sent
    std::optional<FieldError> error;
};

// Validates `input` against `specs` and returns the cleaned values. Unknown keys are ignored,
// so clients may send back a whole record. An empty string or null clears an optional field.
// With `creating`, every required field must be present.
NormalizedFields normalizeFields(const Json::Value &input, const std::vector<FieldSpec> &specs,
                                 bool creating);

bool isIsoDate(const std::string &value);
bool isIsoDateTime(const std::string &value);
std::optional<std::string> normalizeMoney(const std::string &value);

}  // namespace erp::core
