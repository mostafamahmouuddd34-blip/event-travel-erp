#include "core/fields.h"

#include <gtest/gtest.h>

using namespace erp::core;

namespace {

Json::Value obj(std::initializer_list<std::pair<const char *, Json::Value>> items) {
    Json::Value v(Json::objectValue);
    for (const auto &[k, val] : items) {
        v[k] = val;
    }
    return v;
}

const std::vector<FieldSpec> kSpecs = {
    {.name = "name", .type = FieldType::Text, .required = true, .maxLength = 10},
    {.name = "country", .type = FieldType::Country},
    {.name = "currency", .type = FieldType::Currency},
    {.name = "email", .type = FieldType::Email},
    {.name = "site", .type = FieldType::Url},
    {.name = "phone", .type = FieldType::Phone},
    {.name = "day", .type = FieldType::Date},
    {.name = "at", .type = FieldType::DateTime},
    {.name = "rooms", .type = FieldType::Integer, .maxInt = 100},
    {.name = "value", .type = FieldType::Money},
    {.name = "stage", .type = FieldType::Enum, .options = {"a", "b"}},
    {.name = "flag", .type = FieldType::Bool},
    {.name = "ref", .type = FieldType::Uuid},
};

}  // namespace

TEST(Fields, RequiredOnCreateOnly) {
    auto r = normalizeFields(obj({{"country", "de"}}), kSpecs, true);
    ASSERT_TRUE(r.error);
    EXPECT_EQ(r.error->code, "missing_field");
    EXPECT_EQ(r.error->field, "name");

    r = normalizeFields(obj({{"country", "de"}}), kSpecs, false);
    EXPECT_FALSE(r.error);
    EXPECT_EQ(r.values["country"].asString(), "DE");
    EXPECT_FALSE(r.values.isMember("name"));
}

TEST(Fields, RequiredCannotBeCleared) {
    auto r = normalizeFields(obj({{"name", "  "}}), kSpecs, false);
    ASSERT_TRUE(r.error);
    EXPECT_EQ(r.error->code, "missing_field");
}

TEST(Fields, OptionalEmptyClears) {
    auto r = normalizeFields(obj({{"email", ""}, {"phone", Json::Value()}}), kSpecs, false);
    ASSERT_FALSE(r.error);
    EXPECT_TRUE(r.values["email"].isNull());
    EXPECT_TRUE(r.values.isMember("phone"));
    EXPECT_TRUE(r.values["phone"].isNull());
}

TEST(Fields, NormalisesText) {
    auto r = normalizeFields(obj({{"name", "  Acme  "}, {"email", "Sales@ACME.com"},
                                  {"site", "acme.com"}, {"currency", "eur"}, {"ignored", 5}}),
                             kSpecs, true);
    ASSERT_FALSE(r.error);
    EXPECT_EQ(r.values["name"].asString(), "Acme");
    EXPECT_EQ(r.values["email"].asString(), "sales@acme.com");
    EXPECT_EQ(r.values["site"].asString(), "https://acme.com");
    EXPECT_EQ(r.values["currency"].asString(), "EUR");
    EXPECT_FALSE(r.values.isMember("ignored"));
}

TEST(Fields, LengthCountsCharactersNotBytes) {
    // Ten Arabic letters are 20 bytes but within a 10-character limit.
    auto r = normalizeFields(obj({{"name", "ابتثجحخدذر"}}), kSpecs, true);
    EXPECT_FALSE(r.error);
    r = normalizeFields(obj({{"name", "ابتثجحخدذرز"}}), kSpecs, true);
    ASSERT_TRUE(r.error);
    EXPECT_EQ(r.error->code, "too_long");
}

TEST(Fields, RejectsBadValues) {
    const std::vector<std::pair<const char *, Json::Value>> bad = {
        {"country", "DEU"}, {"currency", "E1R"}, {"email", "nope"},   {"phone", "call me"},
        {"day", "2026-02-30"}, {"at", "2026-01-01"}, {"rooms", 101}, {"rooms", -1},
        {"rooms", "12a"},   {"value", "-5"},      {"value", "1.234"}, {"stage", "c"},
        {"flag", "yes"},    {"ref", "123"},       {"name", 42},
    };
    for (const auto &[field, value] : bad) {
        auto r = normalizeFields(obj({{"name", "x"}, {field, value}}), kSpecs, true);
        EXPECT_TRUE(r.error) << field << " accepted " << value.toStyledString();
    }
}

TEST(Fields, AcceptsGoodValues) {
    auto r = normalizeFields(
        obj({{"name", "x"}, {"day", "2028-02-29"}, {"at", "2026-03-01T09:30:00+03:00"},
             {"rooms", "40"}, {"value", 12500}, {"stage", "b"}, {"flag", true},
             {"phone", "+1 (212) 555-0100"}, {"ref", "7B0C2B8E-1D0A-4C55-9F55-2D8E7A3B9C10"}}),
        kSpecs, true);
    ASSERT_FALSE(r.error) << r.error->field;
    EXPECT_EQ(r.values["rooms"].asInt64(), 40);
    EXPECT_EQ(r.values["value"].asString(), "12500.00");
    EXPECT_EQ(r.values["ref"].asString(), "7b0c2b8e-1d0a-4c55-9f55-2d8e7a3b9c10");
}

TEST(Fields, Money) {
    EXPECT_EQ(normalizeMoney("0"), "0.00");
    EXPECT_EQ(normalizeMoney("007.5"), "7.50");
    EXPECT_EQ(normalizeMoney("12.500"), "12.50");
    EXPECT_EQ(normalizeMoney("999999999999.99"), "999999999999.99");
    EXPECT_FALSE(normalizeMoney("1."));
    EXPECT_FALSE(normalizeMoney(".5"));
    EXPECT_FALSE(normalizeMoney("1,000"));
    EXPECT_FALSE(normalizeMoney("1e5"));
    EXPECT_FALSE(normalizeMoney("1000000000000"));
}

TEST(Fields, DateTimes) {
    EXPECT_TRUE(isIsoDateTime("2026-03-01T09:00:00Z"));
    EXPECT_TRUE(isIsoDateTime("2026-03-01T09:00Z"));
    EXPECT_TRUE(isIsoDateTime("2026-03-01T09:00:00.123Z"));
    EXPECT_TRUE(isIsoDateTime("2026-03-01T09:00:00-05:00"));
    EXPECT_FALSE(isIsoDateTime("2026-03-01T24:00:00Z"));
    EXPECT_FALSE(isIsoDateTime("2026-03-01T09:00:00"));
    EXPECT_FALSE(isIsoDateTime("2026-13-01T09:00:00Z"));
}
