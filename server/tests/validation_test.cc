#include "core/validation.h"

#include <gtest/gtest.h>

using namespace erp::core;

TEST(Validation, Emails) {
    EXPECT_TRUE(isPlausibleEmail("sales@agency.com"));
    EXPECT_FALSE(isPlausibleEmail("no-at-sign.com"));
    EXPECT_FALSE(isPlausibleEmail("two@@agency.com"));
    EXPECT_FALSE(isPlausibleEmail("space in@agency.com"));
    EXPECT_FALSE(isPlausibleEmail("x@nodot"));
}

TEST(Validation, Locales) {
    EXPECT_TRUE(isSupportedLocale("en"));
    EXPECT_TRUE(isSupportedLocale("ar"));
    EXPECT_FALSE(isSupportedLocale("fr"));
}

TEST(Validation, Uuids) {
    EXPECT_TRUE(isUuid("3f2a9c1e-5b7d-4e8a-9c21-7d4e5f6a8b90"));
    EXPECT_FALSE(isUuid("3f2a9c1e5b7d4e8a9c217d4e5f6a8b90"));
    EXPECT_FALSE(isUuid("3f2a9c1e-5b7d-4e8a-9c21-7d4e5f6a8bzz"));
}

TEST(Validation, TrimAndLower) {
    EXPECT_EQ(trim("  Sales@Agency.com \n"), "Sales@Agency.com");
    EXPECT_EQ(trim("   "), "");
    EXPECT_EQ(toLower("Sales@Agency.COM"), "sales@agency.com");
}

TEST(Validation, Usernames) {
    EXPECT_TRUE(erp::core::isValidUsername("mustafa"));
    EXPECT_TRUE(erp::core::isValidUsername("m.sobig_h-2"));
    EXPECT_FALSE(erp::core::isValidUsername("ab"));
    EXPECT_FALSE(erp::core::isValidUsername("Mustafa"));
    EXPECT_FALSE(erp::core::isValidUsername(".hidden"));
    EXPECT_FALSE(erp::core::isValidUsername("name@agency"));
    EXPECT_FALSE(erp::core::isValidUsername(std::string(41, 'a')));
}

TEST(Validation, PermissionKeys) {
    EXPECT_TRUE(erp::core::isPermissionKey("bookings.write"));
    EXPECT_TRUE(erp::core::isPermissionKey("pricing.cost.read"));
    EXPECT_FALSE(erp::core::isPermissionKey("bookings"));
    EXPECT_FALSE(erp::core::isPermissionKey("bookings..write"));
    EXPECT_FALSE(erp::core::isPermissionKey("Bookings.Write"));
    EXPECT_FALSE(erp::core::isPermissionKey("x.y'; drop"));
}
