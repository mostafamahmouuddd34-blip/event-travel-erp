#include "http/leads_controller.h"

#include "core/sales.h"
#include "core/validation.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/records.h"
#include "http/sales_queries.h"

namespace erp::http {
namespace {

using core::Scope;
using core::sales::OwnerChoice;

Json::Value nullIfMissing(const Json::Value &v, const char *key) {
    return v.isMember(key) ? v[key] : Json::Value(Json::nullValue);
}

std::string textOf(const Json::Value &v, const char *key) {
    return v.isMember(key) && v[key].isString() ? v[key].asString() : std::string();
}

// Resolves "owner_id" from a request for a lead. Returns the owner id, or "" for unassigned.
drogon::Task<std::string> leadOwner(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                    const Json::Value &body, bool present) {
    const Scope assign = ctx.permissions.scopeFor("leads.assign");
    const Scope write = ctx.permissions.scopeFor("leads.write");
    if (!present) {
        co_return ctx.userId;
    }
    const auto requested = optString(body, "owner_id");
    const OwnerChoice choice = (!requested || requested->empty()) ? OwnerChoice::Unassigned
                               : core::toLower(*requested) == ctx.userId ? OwnerChoice::Self
                                                                          : OwnerChoice::Other;
    if (!core::sales::mayChooseLeadOwner(choice, assign, write)) {
        throw ApiError(drogon::k403Forbidden, "forbidden", "Missing permission: leads.assign");
    }
    if (choice == OwnerChoice::Other) {
        co_await requireAssignable(db, ctx, assign, core::toLower(*requested), "leads.write");
        co_return core::toLower(*requested);
    }
    co_return choice == OwnerChoice::Self ? ctx.userId : std::string();
}

void throwRule(const std::string &code) {
    if (code == "reason_required") {
        throw ApiError::badRequest(code, "Give a reason when disqualifying a lead");
    }
    if (code == "use_convert") {
        throw ApiError::badRequest(code, "Use Convert to turn a lead into a client");
    }
    throw ApiError(drogon::k409Conflict, code, "This lead was converted and can no longer change");
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> LeadsController::list(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto a = scopeArgs(*ctx, ctx->require("leads.read"));
    const std::string status = queryParam(req, "status");
    const std::string owner = queryParam(req, "owner");
    const std::string eventId = queryParam(req, "event_id");
    const std::string search = queryParam(req, "q");
    const bool openOnly = queryParam(req, "open") == "1";
    if (!eventId.empty() && !core::isUuid(eventId)) {
        throw ApiError::badRequest("invalid_field", "event_id must be an event id");
    }

    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        leadSelect() + " AND " + leadScopeSql() +
            " AND ($4 = '' OR l.status = $4) "
            " AND ($5 = '' OR ($5 = 'me' AND l.owner_id = $1::uuid) "
            "      OR ($5 = 'unassigned' AND l.owner_id IS NULL) "
            "      OR (l.owner_id::text = $5)) "
            " AND ($6 = '' OR l.event_id = NULLIF($6, '')::uuid) "
            " AND ($7 = '' OR l.company_name ILIKE '%' || $7 || '%' "
            "      OR l.contact_name ILIKE '%' || $7 || '%' OR l.contact_email ILIKE '%' || $7 || '%') "
            " AND (NOT $8::boolean OR l.status NOT IN ('converted', 'disqualified')) "
            "ORDER BY l.created_at DESC LIMIT $9::int",
        a.userId, a.departmentId, a.scope, status, owner, eventId, search,
        std::string(openOnly ? "true" : "false"), std::to_string(limitParam(req, 200)));
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> LeadsController::get(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("leads.read");
    requireUuid(id, "Lead");
    co_return jsonResponse(co_await fetchLead(drogon::app().getDbClient(), *ctx, scope, id));
}

drogon::Task<drogon::HttpResponsePtr> LeadsController::create(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    ctx->require("leads.write");
    const auto &body = requireJsonBody(req);
    Json::Value values = normalizeOrThrow(body, core::sales::leadFields(), true);
    const std::string status = values.get("status", Json::Value()).isString() ? values["status"].asString() : "new";
    if (auto rule = core::sales::checkLeadStatusChange("new", status, !nullIfMissing(values, "disqualify_reason").isNull())) {
        throwRule(*rule);
    }

    auto db = drogon::app().getDbClient();
    const std::string owner = co_await leadOwner(db, *ctx, body, body.isMember("owner_id"));
    values["status"] = status;
    if (!values.isMember("source") || values["source"].isNull()) {
        values["source"] = "research";
    }
    values["owner_id"] = owner.empty() ? Json::Value() : Json::Value(owner);
    values["created_by"] = ctx->userId;
    auto columns = columnsOf(core::sales::leadFields());
    columns.insert(columns.end(), {"owner_id", "created_by"});

    auto tx = TxGuard(co_await db->newTransactionCoro());
    const std::string id = co_await insertRecord(tx.get(), "leads", columns, values);
    const Json::Value after = co_await fetchLead(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "lead.create",
                                   .entityType = "lead", .entityId = id, .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> LeadsController::update(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("leads.write");
    requireUuid(id, "Lead");
    Json::Value changes = normalizeOrThrow(requireJsonBody(req), core::sales::leadFields(), false);

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM leads WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchLead(tx.get(), *ctx, scope, id);
    const std::string from = before["status"].asString();
    const std::string to = changes.isMember("status") ? changes["status"].asString() : from;
    const Json::Value reason =
        changes.isMember("disqualify_reason") ? changes["disqualify_reason"] : before["disqualify_reason"];
    if (auto rule = core::sales::checkLeadStatusChange(from, to, !reason.isNull())) {
        throwRule(*rule);
    }
    if (to != "disqualified") {
        changes["disqualify_reason"] = Json::Value();  // reopening a lead clears the old reason
    }
    co_await updateRecord(tx.get(), "leads", id, columnsOf(core::sales::leadFields()), changes);
    const Json::Value after = co_await fetchLead(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "lead.update",
                                   .entityType = "lead", .entityId = id, .before = before,
                                   .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> LeadsController::assign(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("leads.assign");
    requireUuid(id, "Lead");
    const auto &body = requireJsonBody(req);
    if (!body.isMember("owner_id")) {
        throw ApiError::badRequest("missing_field", "owner_id is required (null to unassign)");
    }

    auto db = drogon::app().getDbClient();
    const std::string owner = co_await leadOwner(db, *ctx, body, true);
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM leads WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchLead(tx.get(), *ctx, scope, id);
    if (before["status"].asString() == "converted") {
        throwRule("lead_converted");
    }
    co_await tx->execSqlCoro(
        "UPDATE leads SET owner_id = NULLIF($2, '')::uuid, updated_at = now() WHERE id = $1::uuid",
        id, owner);
    const Json::Value after = co_await fetchLead(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "lead.assign",
                                   .entityType = "lead", .entityId = id, .before = before,
                                   .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> LeadsController::convert(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope leadScope = ctx->require("leads.write");
    const Scope crmScope = ctx->require("crm.write");
    ctx->require("pipeline.write");
    requireUuid(id, "Lead");
    const auto &body = requireJsonBody(req);
    const auto companyIdIn = optString(body, "company_id");
    if (companyIdIn && !companyIdIn->empty() && !core::isUuid(*companyIdIn)) {
        throw ApiError::badRequest("invalid_field", "company_id must be a company id");
    }
    // Optional deal details captured at conversion time.
    Json::Value deal = normalizeOrThrow(body, core::sales::opportunityFields(), false);

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM leads WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value lead = co_await fetchLead(tx.get(), *ctx, leadScope, id);
    if (lead["status"].asString() == "converted") {
        throwRule("lead_converted");
    }
    if (lead["status"].asString() == "disqualified") {
        throw ApiError::badRequest("lead_disqualified", "Reopen a disqualified lead before converting it");
    }
    const std::string owner = lead["owner"].isNull() ? ctx->userId : lead["owner"]["id"].asString();
    const std::string ip = clientIp(req);

    // 1. The client company: the one chosen, else an existing record with the same name, else new.
    std::string companyId;
    if (companyIdIn && !companyIdIn->empty()) {
        companyId = (co_await fetchCompany(tx.get(), *ctx, crmScope, core::toLower(*companyIdIn)))["id"].asString();
    } else {
        const auto existing = co_await tx->execSqlCoro(
            "SELECT id FROM companies WHERE lower(name) = lower($1)", lead["company_name"].asString());
        if (!existing.empty()) {
            companyId = existing[0]["id"].as<std::string>();
            // It exists but belongs to someone outside the caller's reach: do not attach silently.
            bool visible = true;
            try {
                co_await fetchCompany(tx.get(), *ctx, crmScope, companyId);
            } catch (const ApiError &) {
                visible = false;
            }
            if (!visible) {
                throw ApiError(drogon::k409Conflict, "company_exists",
                               "This company is already a client of a colleague; ask your manager");
            }
        }
    }
    if (companyId.empty()) {
        Json::Value company(Json::objectValue);
        company["name"] = lead["company_name"];
        company["country"] = lead["country"];
        company["industry"] = lead["industry"];
        company["website"] = lead["website"];
        company["owner_id"] = owner;
        companyId = co_await insertRecord(tx.get(), "companies",
                                          {"name", "country", "industry", "website", "owner_id"}, company);
        co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "company.create",
                                       .entityType = "company", .entityId = companyId,
                                       .after = co_await fetchCompany(tx.get(), *ctx, Scope::All, companyId),
                                       .ip = ip});
    }

    // 2. The contact person, reusing one with the same email or name at that company.
    std::string contactId;
    const std::string contactName = textOf(lead, "contact_name");
    if (!contactName.empty()) {
        const auto found = co_await tx->execSqlCoro(
            "SELECT id FROM contacts WHERE company_id = $1::uuid "
            "AND ((NULLIF($2, '') IS NOT NULL AND lower(email) = lower($2)) OR lower(full_name) = lower($3)) "
            "LIMIT 1",
            companyId, textOf(lead, "contact_email"), contactName);
        if (!found.empty()) {
            contactId = found[0]["id"].as<std::string>();
        } else {
            const auto count = co_await tx->execSqlCoro(
                "SELECT count(*)::int AS n FROM contacts WHERE company_id = $1::uuid", companyId);
            Json::Value contact(Json::objectValue);
            contact["company_id"] = companyId;
            contact["full_name"] = contactName;
            contact["job_title"] = lead["contact_title"];
            contact["email"] = lead["contact_email"];
            contact["phone"] = lead["contact_phone"];
            contact["locale"] = "en";
            contact["is_primary"] = count[0]["n"].as<int>() == 0;
            contactId = co_await insertRecord(
                tx.get(), "contacts",
                {"company_id", "full_name", "job_title", "email", "phone", "locale", "is_primary"}, contact);
            Json::Value audited = contact;
            audited["id"] = contactId;
            co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "contact.create",
                                           .entityType = "contact", .entityId = contactId,
                                           .after = audited, .ip = ip});
        }
    }

    // 3. The opportunity, carrying the event and any deal details given now.
    const std::string eventName = lead["event"].isNull() ? "" : lead["event"]["name"].asString();
    Json::Value opp(Json::objectValue);
    opp["title"] = deal.isMember("title") && !deal["title"].isNull()
                       ? deal["title"]
                       : Json::Value(core::sales::defaultOpportunityTitle(lead["company_name"].asString(), eventName));
    opp["company_id"] = companyId;
    opp["contact_id"] = contactId.empty() ? Json::Value() : Json::Value(contactId);
    opp["event_id"] = lead["event"].isNull() ? Json::Value() : lead["event"]["id"];
    opp["stage"] = "prospecting";
    opp["estimated_value"] = deal.isMember("estimated_value") && !deal["estimated_value"].isNull()
                                 ? deal["estimated_value"] : Json::Value("0.00");
    opp["currency"] = deal.isMember("currency") && !deal["currency"].isNull() ? deal["currency"] : Json::Value("USD");
    opp["rooms"] = nullIfMissing(deal, "rooms");
    opp["nights"] = nullIfMissing(deal, "nights");
    opp["expected_close"] = nullIfMissing(deal, "expected_close");
    opp["notes"] = lead["notes"];
    opp["owner_id"] = owner;
    opp["lead_id"] = id;
    const std::string oppId = co_await insertRecord(
        tx.get(), "opportunities",
        {"title", "company_id", "contact_id", "event_id", "stage", "estimated_value", "currency",
         "rooms", "nights", "expected_close", "notes", "owner_id", "lead_id"},
        opp);
    const Json::Value opportunity = co_await fetchOpportunity(tx.get(), *ctx, Scope::All, oppId);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "opportunity.create",
                                   .entityType = "opportunity", .entityId = oppId,
                                   .after = opportunity, .ip = ip});

    // 4. Close the lead, pointing at what it became.
    co_await tx->execSqlCoro(
        "UPDATE leads SET status = 'converted', converted_at = now(), company_id = $2::uuid, "
        "  opportunity_id = $3::uuid, owner_id = $4::uuid, updated_at = now() WHERE id = $1::uuid",
        id, companyId, oppId, owner);
    const Json::Value after = co_await fetchLead(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "lead.convert",
                                   .entityType = "lead", .entityId = id, .before = lead,
                                   .after = after, .ip = ip});
    co_await tx.commit();

    Json::Value out;
    out["lead"] = after;
    out["company_id"] = companyId;
    out["contact_id"] = contactId.empty() ? Json::Value() : Json::Value(contactId);
    out["opportunity"] = opportunity;
    co_return jsonResponse(out, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> LeadsController::assignees(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const std::string module = queryParam(req, "module");
    std::string holds;
    Scope reach;
    if (module == "leads") {
        ctx->require("leads.write");
        holds = "leads.write";
        reach = ctx->permissions.scopeFor("leads.assign");
    } else if (module == "crm") {
        holds = "crm.write";
        reach = ctx->require("crm.write");
    } else if (module == "pipeline") {
        holds = "pipeline.write";
        reach = ctx->require("pipeline.write");
    } else if (module == "bookings") {
        holds = "bookings.write";
        reach = ctx->require("bookings.write");
    } else {
        throw ApiError::badRequest("invalid_field", "module must be leads, crm, pipeline or bookings");
    }
    // Without assign rights the only possible owner is yourself.
    const auto a = scopeArgs(*ctx, reach == Scope::None ? Scope::Own : reach);
    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        "SELECT json_build_object('id', u.id, 'full_name', u.full_name, "
        "  'department', (SELECT code FROM departments d WHERE d.id = u.department_id))::text "
        "FROM users u WHERE u.is_active "
        "  AND (CASE $3::int WHEN 4 THEN TRUE "
        "         WHEN 3 THEN (u.department_id = NULLIF($2, '')::int OR u.id = $1::uuid) "
        "         WHEN 2 THEN (u.manager_id = $1::uuid OR u.id = $1::uuid) "
        "         ELSE u.id = $1::uuid END) "
        "  AND EXISTS (SELECT 1 FROM user_roles ur JOIN role_permissions rp ON rp.role_id = ur.role_id "
        "              WHERE ur.user_id = u.id AND rp.permission_key = $4) "
        "ORDER BY u.full_name",
        a.userId, a.departmentId, a.scope, holds);
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

}  // namespace erp::http
