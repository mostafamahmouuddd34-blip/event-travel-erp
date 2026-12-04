#include "core/sales.h"

#include <gtest/gtest.h>

using namespace erp::core;
using namespace erp::core::sales;

TEST(Sales, EventDates) {
    EXPECT_TRUE(eventDatesValid("2026-03-01", "2026-03-04"));
    EXPECT_TRUE(eventDatesValid("2026-03-01", "2026-03-01"));
    EXPECT_FALSE(eventDatesValid("2026-03-04", "2026-03-01"));
    EXPECT_FALSE(eventDatesValid("2026-03-04", "soon"));
}

TEST(Sales, DraftEventsVisibleToCalendarBuildersOnly) {
    PermissionSet sales;
    sales.grant("events.read", Scope::All);
    EXPECT_FALSE(seesDraftEvents(sales));

    PermissionSet research = sales;
    research.grant("events.write", Scope::All);
    EXPECT_TRUE(seesDraftEvents(research));

    PermissionSet owner = sales;
    owner.grant("events.approve", Scope::All);
    EXPECT_TRUE(seesDraftEvents(owner));
}

TEST(Sales, LeadStatusChanges) {
    EXPECT_FALSE(checkLeadStatusChange("new", "contacted", false));
    EXPECT_FALSE(checkLeadStatusChange("disqualified", "new", false));
    EXPECT_EQ(checkLeadStatusChange("new", "disqualified", false), "reason_required");
    EXPECT_FALSE(checkLeadStatusChange("new", "disqualified", true));
    EXPECT_EQ(checkLeadStatusChange("qualified", "converted", false), "use_convert");
    EXPECT_EQ(checkLeadStatusChange("converted", "new", false), "lead_converted");
    EXPECT_EQ(checkLeadStatusChange("converted", "converted", false), "lead_converted");
}

TEST(Sales, LeadOwnerChoice) {
    // A sales executive (own scope, no assign) can only keep leads for themselves.
    EXPECT_TRUE(mayChooseLeadOwner(OwnerChoice::Self, Scope::None, Scope::Own));
    EXPECT_FALSE(mayChooseLeadOwner(OwnerChoice::Other, Scope::None, Scope::Own));
    EXPECT_FALSE(mayChooseLeadOwner(OwnerChoice::Unassigned, Scope::None, Scope::Own));
    // A researcher fills the unassigned pool but does not hand leads to people.
    EXPECT_TRUE(mayChooseLeadOwner(OwnerChoice::Unassigned, Scope::None, Scope::All));
    EXPECT_FALSE(mayChooseLeadOwner(OwnerChoice::Other, Scope::None, Scope::All));
    // A sales manager assigns.
    EXPECT_TRUE(mayChooseLeadOwner(OwnerChoice::Other, Scope::Team, Scope::Team));
    EXPECT_TRUE(mayChooseLeadOwner(OwnerChoice::Unassigned, Scope::Team, Scope::Team));
}

TEST(Sales, Stages) {
    EXPECT_TRUE(isClosedStage("won"));
    EXPECT_TRUE(isClosedStage("lost"));
    EXPECT_FALSE(isClosedStage("proposal"));
    EXPECT_EQ(checkStageChange("lost", false), "reason_required");
    EXPECT_FALSE(checkStageChange("lost", true));
    EXPECT_FALSE(checkStageChange("won", false));
    EXPECT_EQ(checkStageChange("closed", false), "invalid_field");
    EXPECT_EQ(stageProbability("negotiation"), 70);
    EXPECT_EQ(stageProbability("lost"), 0);
}

TEST(Sales, DefaultTitle) {
    EXPECT_EQ(defaultOpportunityTitle("Acme", "Arab Health 2027"), "Acme · Arab Health 2027");
    EXPECT_EQ(defaultOpportunityTitle("Acme", ""), "Acme");
}

TEST(Sales, FieldListsAreConsistent) {
    for (const auto *list : {&eventFields(), &companyFields(), &contactFields(), &leadFields(),
                             &opportunityFields(), &activityFields()}) {
        EXPECT_FALSE(list->empty());
        for (const auto &spec : *list) {
            EXPECT_FALSE(spec.name.empty());
            if (spec.type == FieldType::Enum) {
                EXPECT_FALSE(spec.options.empty()) << spec.name;
            }
        }
    }
}
