#include "http/crm_controller.h"

#include "core/sales.h"
#include "http/api.h"
#include "http/audit.h"
#include "http/auth.h"
#include "http/records.h"
#include "http/sales_queries.h"

namespace erp::http {
namespace {

using core::Scope;

drogon::Task<Json::Value> fetchContact(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                       Scope scope, const std::string &id) {
    const auto a = scopeArgs(ctx, scope);
    const auto rows = co_await db->execSqlCoro(
        contactSelect() + " AND " + ownerScopeSql("c.owner_id") + " AND ct.id = $4::uuid",
        a.userId, a.departmentId, a.scope, id);
    if (rows.empty()) {
        throw ApiError::notFound("Contact");
    }
    co_return firstJson(rows);
}

// Owner on create or update: yourself by default; someone else must hold crm.write and be
// within your crm.write reach.
drogon::Task<std::optional<std::string>> ownerFromBody(const drogon::orm::DbClientPtr &db,
                                                       const UserContext &ctx, Scope writeScope,
                                                       const Json::Value &body) {
    auto owner = optString(body, "owner_id");
    if (!owner || owner->empty()) {
        co_return std::nullopt;
    }
    if (*owner != ctx.userId) {
        co_await requireAssignable(db, ctx, writeScope, *owner, "crm.write");
    }
    co_return owner;
}

// Only one primary contact per company.
drogon::Task<> keepSinglePrimary(const drogon::orm::DbClientPtr &db, const std::string &companyId,
                                 const std::string &contactId) {
    co_await db->execSqlCoro(
        "UPDATE contacts SET is_primary = FALSE, updated_at = now() "
        "WHERE company_id = $1::uuid AND id <> $2::uuid AND is_primary",
        companyId, contactId);
}

}  // namespace

drogon::Task<drogon::HttpResponsePtr> CrmController::listCompanies(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const auto a = scopeArgs(*ctx, ctx->require("crm.read"));
    const std::string search = queryParam(req, "q");
    const std::string owner = queryParam(req, "owner");
    auto db = drogon::app().getDbClient();
    const auto rows = co_await db->execSqlCoro(
        companySelect() + " AND " + ownerScopeSql("c.owner_id") +
            " AND ($4 = '' OR c.name ILIKE '%' || $4 || '%' OR c.city ILIKE '%' || $4 || '%' "
            "      OR c.industry ILIKE '%' || $4 || '%' "
            "      OR EXISTS (SELECT 1 FROM contacts x WHERE x.company_id = c.id "
            "                 AND (x.full_name ILIKE '%' || $4 || '%' OR x.email ILIKE '%' || $4 || '%'))) "
            " AND ($5 = '' OR ($5 = 'me' AND c.owner_id = $1::uuid) "
            "      OR ($5 <> 'me' AND c.owner_id::text = $5)) "
            "ORDER BY c.name LIMIT $6::int",
        a.userId, a.departmentId, a.scope, search, owner, std::to_string(limitParam(req, 200)));
    Json::Value body;
    body["data"] = allJson(rows);
    co_return jsonResponse(body);
}

drogon::Task<drogon::HttpResponsePtr> CrmController::getCompany(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("crm.read");
    requireUuid(id, "Company");
    auto db = drogon::app().getDbClient();
    Json::Value company = co_await fetchCompany(db, *ctx, scope, id);

    const auto contacts = co_await db->execSqlCoro(
        contactSelect() + " AND ct.company_id = $1::uuid ORDER BY ct.is_primary DESC, ct.full_name", id);
    company["contacts"] = allJson(contacts);

    // Deals are shown only to people who may see the pipeline, and only within their reach.
    const Scope pipeline = ctx->permissions.scopeFor("pipeline.read");
    if (pipeline != Scope::None) {
        const auto a = scopeArgs(*ctx, pipeline);
        const auto deals = co_await db->execSqlCoro(
            opportunitySelect() + " AND " + ownerScopeSql("o.owner_id") +
                " AND o.company_id = $4::uuid ORDER BY o.created_at DESC",
            a.userId, a.departmentId, a.scope, id);
        company["opportunities"] = allJson(deals);
    }
    co_return jsonResponse(company);
}

drogon::Task<drogon::HttpResponsePtr> CrmController::createCompany(drogon::HttpRequestPtr req) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("crm.create");
    const auto &body = requireJsonBody(req);
    Json::Value values = normalizeOrThrow(body, core::sales::companyFields(), true);

    auto db = drogon::app().getDbClient();
    values["owner_id"] = (co_await ownerFromBody(db, *ctx, scope, body)).value_or(ctx->userId);
    auto columns = columnsOf(core::sales::companyFields());
    columns.push_back("owner_id");

    auto tx = TxGuard(co_await db->newTransactionCoro());
    const std::string id = co_await insertRecord(tx.get(), "companies", columns, values);
    const Json::Value after = co_await fetchCompany(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "company.create",
                                   .entityType = "company", .entityId = id, .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> CrmController::updateCompany(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("crm.write");
    requireUuid(id, "Company");
    const auto &body = requireJsonBody(req);
    Json::Value changes = normalizeOrThrow(body, core::sales::companyFields(), false);

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM companies WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchCompany(tx.get(), *ctx, scope, id);
    if (auto owner = co_await ownerFromBody(db, *ctx, scope, body)) {
        changes["owner_id"] = *owner;
    }
    auto columns = columnsOf(core::sales::companyFields());
    columns.push_back("owner_id");
    co_await updateRecord(tx.get(), "companies", id, columns, changes);
    const Json::Value after = co_await fetchCompany(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "company.update",
                                   .entityType = "company", .entityId = id, .before = before,
                                   .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

drogon::Task<drogon::HttpResponsePtr> CrmController::createContact(drogon::HttpRequestPtr req, std::string companyId) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("crm.create");
    requireUuid(companyId, "Company");
    Json::Value values = normalizeOrThrow(requireJsonBody(req), core::sales::contactFields(), true);
    values["company_id"] = companyId;
    if (!values.isMember("locale") || values["locale"].isNull()) {
        values["locale"] = "en";
    }
    if (!values.isMember("is_primary") || values["is_primary"].isNull()) {
        values["is_primary"] = false;
    }
    auto columns = columnsOf(core::sales::contactFields());
    columns.push_back("company_id");

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await fetchCompany(tx.get(), *ctx, scope, companyId);  // 404 outside the caller's reach
    const std::string id = co_await insertRecord(tx.get(), "contacts", columns, values);
    if (values["is_primary"].asBool()) {
        co_await keepSinglePrimary(tx.get(), companyId, id);
    }
    const Json::Value after = co_await fetchContact(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "contact.create",
                                   .entityType = "contact", .entityId = id, .after = after,
                                   .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after, drogon::k201Created);
}

drogon::Task<drogon::HttpResponsePtr> CrmController::updateContact(drogon::HttpRequestPtr req, std::string id) {
    const auto ctx = co_await requireUser(req);
    const Scope scope = ctx->require("crm.write");
    requireUuid(id, "Contact");
    const Json::Value changes = normalizeOrThrow(requireJsonBody(req), core::sales::contactFields(), false);

    auto db = drogon::app().getDbClient();
    auto tx = TxGuard(co_await db->newTransactionCoro());
    co_await tx->execSqlCoro("SELECT 1 FROM contacts WHERE id = $1::uuid FOR UPDATE", id);
    const Json::Value before = co_await fetchContact(tx.get(), *ctx, scope, id);
    co_await updateRecord(tx.get(), "contacts", id, columnsOf(core::sales::contactFields()), changes);
    if (changes.get("is_primary", false).asBool()) {
        co_await keepSinglePrimary(tx.get(), before["company_id"].asString(), id);
    }
    const Json::Value after = co_await fetchContact(tx.get(), *ctx, Scope::All, id);
    co_await writeAudit(tx.get(), {.actorUserId = ctx->userId, .action = "contact.update",
                                   .entityType = "contact", .entityId = id, .before = before,
                                   .after = after, .ip = clientIp(req)});
    co_await tx.commit();
    co_return jsonResponse(after);
}

}  // namespace erp::http
