#pragma once

#include "core/fields.h"
#include "core/permissions.h"

#include <optional>
#include <string>
#include <vector>

namespace erp::core::sales {

// ---- Field lists: what a client may send for each record --------------------------------
const std::vector<FieldSpec> &eventFields();
const std::vector<FieldSpec> &companyFields();
const std::vector<FieldSpec> &contactFields();
const std::vector<FieldSpec> &leadFields();
const std::vector<FieldSpec> &opportunityFields();
const std::vector<FieldSpec> &activityFields();

const std::vector<std::string> &leadStatuses();
const std::vector<std::string> &opportunityStages();

// ---- Events -----------------------------------------------------------------------------
// end_date may not be before start_date (both YYYY-MM-DD).
bool eventDatesValid(const std::string &start, const std::string &end);

// Who may see draft events: the people who build and approve the calendar. Everyone else
// (sales, operations) sees only events that are open for business.
bool seesDraftEvents(const PermissionSet &permissions);

// ---- Leads ------------------------------------------------------------------------------
// Checks a status change made by editing a lead. Returns an error code, or nothing when the
// change is allowed. Conversion goes through its own action, so "converted" is never set here,
// and a converted lead is closed for editing.
std::optional<std::string> checkLeadStatusChange(const std::string &from, const std::string &to,
                                                 bool hasDisqualifyReason);

enum class OwnerChoice { Self, Other, Unassigned };

// Whether the caller may give a lead this owner. Handing a lead to someone else needs
// leads.assign; leaving it unassigned (in the pool) needs leads.assign or leads.write at
// "all" (researchers filling the pool). Whether "someone else" is within the caller's reach
// is checked against the database separately.
bool mayChooseLeadOwner(OwnerChoice choice, Scope assignScope, Scope writeScope);

// ---- Opportunities ----------------------------------------------------------------------
bool isClosedStage(const std::string &stage);

// Checks a stage change. "lost" needs a reason. Returns an error code or nothing.
std::optional<std::string> checkStageChange(const std::string &to, bool hasLostReason);

// Default deal name when a lead is converted: "Company · Event" or just "Company".
std::string defaultOpportunityTitle(const std::string &company, const std::string &eventName);

// Probability used for the weighted pipeline value, by stage, in percent.
int stageProbability(const std::string &stage);

}  // namespace erp::core::sales
