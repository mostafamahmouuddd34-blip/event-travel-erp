#include "core/permissions.h"

#include <gtest/gtest.h>

using erp::core::PermissionSet;
using erp::core::Scope;

TEST(PermissionSet, MissingPermissionHasNoScope) {
    PermissionSet set;
    EXPECT_EQ(set.scopeFor("crm.read"), Scope::None);
    EXPECT_FALSE(set.allows("crm.read"));
}

TEST(PermissionSet, WidestScopeAcrossRolesWins) {
    PermissionSet set;
    set.grant("leads.read", Scope::Own);
    set.grant("leads.read", Scope::Department);
    set.grant("leads.read", Scope::Team);
    EXPECT_EQ(set.scopeFor("leads.read"), Scope::Department);
}

TEST(PermissionSet, AllowsComparesAgainstMinimumScope) {
    PermissionSet set;
    set.grant("users.manage", Scope::Team);
    EXPECT_TRUE(set.allows("users.manage", Scope::Own));
    EXPECT_TRUE(set.allows("users.manage", Scope::Team));
    EXPECT_FALSE(set.allows("users.manage", Scope::All));
}

TEST(Scope, ConvertsFromDatabaseIntegers) {
    EXPECT_EQ(erp::core::scopeFromInt(1), Scope::Own);
    EXPECT_EQ(erp::core::scopeFromInt(4), Scope::All);
    EXPECT_FALSE(erp::core::scopeFromInt(0).has_value());
    EXPECT_FALSE(erp::core::scopeFromInt(5).has_value());
    EXPECT_EQ(erp::core::scopeName(Scope::Department), "department");
}
