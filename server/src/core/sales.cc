#include "core/sales.h"

#include <algorithm>

namespace erp::core::sales {

using T = FieldType;

const std::vector<std::string> &leadStatuses() {
    static const std::vector<std::string> v = {"new", "contacted", "qualified", "disqualified",
                                               "converted"};
    return v;
}

const std::vector<std::string> &opportunityStages() {
    static const std::vector<std::string> v = {"prospecting", "proposal", "negotiation", "won",
                                               "lost"};
    return v;
}

const std::vector<FieldSpec> &eventFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "name", .type = T::Text, .required = true},
        {.name = "industry", .type = T::Text, .maxLength = 100},
        {.name = "city", .type = T::Text, .required = true, .maxLength = 100},
        {.name = "country", .type = T::Country, .required = true},
        {.name = "venue", .type = T::Text},
        {.name = "start_date", .type = T::Date, .required = true},
        {.name = "end_date", .type = T::Date, .required = true},
        {.name = "website", .type = T::Url, .maxLength = 300},
        {.name = "organizer", .type = T::Text},
        {.name = "expected_visitors", .type = T::Integer, .maxInt = 10'000'000},
        {.name = "expected_exhibitors", .type = T::Integer, .maxInt = 1'000'000},
        {.name = "notes", .type = T::LongText},
    };
    return v;
}

const std::vector<FieldSpec> &companyFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "name", .type = T::Text, .required = true},
        {.name = "industry", .type = T::Text, .maxLength = 100},
        {.name = "country", .type = T::Country},
        {.name = "city", .type = T::Text, .maxLength = 100},
        {.name = "website", .type = T::Url, .maxLength = 300},
        {.name = "phone", .type = T::Phone, .maxLength = 40},
        {.name = "email", .type = T::Email, .maxLength = 254},
        {.name = "notes", .type = T::LongText},
    };
    return v;
}

const std::vector<FieldSpec> &contactFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "full_name", .type = T::Text, .required = true},
        {.name = "job_title", .type = T::Text, .maxLength = 100},
        {.name = "email", .type = T::Email, .maxLength = 254},
        {.name = "phone", .type = T::Phone, .maxLength = 40},
        {.name = "locale", .type = T::Enum, .options = {"en", "ar"}},
        {.name = "is_primary", .type = T::Bool},
        {.name = "notes", .type = T::LongText},
    };
    return v;
}

const std::vector<FieldSpec> &leadFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "company_name", .type = T::Text, .required = true},
        {.name = "contact_name", .type = T::Text},
        {.name = "contact_title", .type = T::Text, .maxLength = 100},
        {.name = "contact_email", .type = T::Email, .maxLength = 254},
        {.name = "contact_phone", .type = T::Phone, .maxLength = 40},
        {.name = "country", .type = T::Country},
        {.name = "industry", .type = T::Text, .maxLength = 100},
        {.name = "website", .type = T::Url, .maxLength = 300},
        {.name = "event_id", .type = T::Uuid},
        {.name = "source", .type = T::Enum,
         .options = {"research", "exhibitor_list", "referral", "website", "inbound", "import", "other"}},
        {.name = "status", .type = T::Enum, .options = leadStatuses()},
        {.name = "disqualify_reason", .type = T::Text, .maxLength = 300},
        {.name = "notes", .type = T::LongText},
    };
    return v;
}

const std::vector<FieldSpec> &opportunityFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "title", .type = T::Text, .required = true},
        {.name = "company_id", .type = T::Uuid, .required = true},
        {.name = "contact_id", .type = T::Uuid},
        {.name = "event_id", .type = T::Uuid},
        {.name = "stage", .type = T::Enum, .options = opportunityStages()},
        {.name = "estimated_value", .type = T::Money},
        {.name = "currency", .type = T::Currency},
        {.name = "rooms", .type = T::Integer, .maxInt = 100'000},
        {.name = "nights", .type = T::Integer, .maxInt = 365},
        {.name = "expected_close", .type = T::Date},
        {.name = "lost_reason", .type = T::Text, .maxLength = 300},
        {.name = "notes", .type = T::LongText},
    };
    return v;
}

const std::vector<FieldSpec> &activityFields() {
    static const std::vector<FieldSpec> v = {
        {.name = "kind", .type = T::Enum, .required = true,
         .options = {"call", "email", "meeting", "note", "task"}},
        {.name = "subject", .type = T::Text, .required = true},
        {.name = "body", .type = T::LongText},
        {.name = "due_at", .type = T::DateTime},
        {.name = "done", .type = T::Bool},
        {.name = "owner_id", .type = T::Uuid},
    };
    return v;
}

bool eventDatesValid(const std::string &start, const std::string &end) {
    // ISO dates compare correctly as text.
    return isIsoDate(start) && isIsoDate(end) && end >= start;
}

bool seesDraftEvents(const PermissionSet &permissions) {
    return permissions.allows("events.write") || permissions.allows("events.approve");
}

std::optional<std::string> checkLeadStatusChange(const std::string &from, const std::string &to,
                                                 bool hasDisqualifyReason) {
    if (from == "converted") {
        return "lead_converted";
    }
    if (to == "converted" && from != "converted") {
        return "use_convert";
    }
    if (to == "disqualified" && !hasDisqualifyReason) {
        return "reason_required";
    }
    return std::nullopt;
}

bool mayChooseLeadOwner(OwnerChoice choice, Scope assignScope, Scope writeScope) {
    switch (choice) {
    case OwnerChoice::Self:
        return true;
    case OwnerChoice::Other:
        return assignScope >= Scope::Own;
    case OwnerChoice::Unassigned:
        return assignScope >= Scope::Own || writeScope == Scope::All;
    }
    return false;
}

bool isClosedStage(const std::string &stage) { return stage == "won" || stage == "lost"; }

std::optional<std::string> checkStageChange(const std::string &to, bool hasLostReason) {
    const auto &stages = opportunityStages();
    if (std::find(stages.begin(), stages.end(), to) == stages.end()) {
        return "invalid_field";
    }
    if (to == "lost" && !hasLostReason) {
        return "reason_required";
    }
    return std::nullopt;
}

std::string defaultOpportunityTitle(const std::string &company, const std::string &eventName) {
    return eventName.empty() ? company : company + " · " + eventName;
}

int stageProbability(const std::string &stage) {
    if (stage == "prospecting") return 10;
    if (stage == "proposal") return 40;
    if (stage == "negotiation") return 70;
    if (stage == "won") return 100;
    return 0;
}

}  // namespace erp::core::sales
