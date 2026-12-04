#include "http/sales_queries.h"

#include "http/api.h"
#include "http/records.h"

namespace erp::http {

namespace {
std::string person(const std::string &alias) {
    return "CASE WHEN " + alias + ".id IS NULL THEN NULL ELSE json_build_object('id', " + alias +
           ".id, 'full_name', " + alias + ".full_name) END";
}
}  // namespace

std::string companySelect() {
    return "SELECT json_build_object("
           "  'id', c.id, 'name', c.name, 'industry', c.industry, 'country', c.country, "
           "  'city', c.city, 'website', c.website, 'phone', c.phone, 'email', c.email, "
           "  'notes', c.notes, 'owner', " + person("cu") + ", "
           "  'contact_count', (SELECT count(*) FROM contacts x WHERE x.company_id = c.id), "
           "  'primary_contact', (SELECT json_build_object('id', x.id, 'full_name', x.full_name, "
           "                       'email', x.email, 'phone', x.phone) FROM contacts x "
           "                      WHERE x.company_id = c.id ORDER BY x.is_primary DESC, x.created_at LIMIT 1), "
           "  'open_opportunities', (SELECT count(*) FROM opportunities x "
           "                         WHERE x.company_id = c.id AND x.stage NOT IN ('won', 'lost')), "
           "  'created_at', iso_utc(c.created_at), 'updated_at', iso_utc(c.updated_at) "
           ")::text "
           "FROM companies c JOIN users cu ON cu.id = c.owner_id WHERE TRUE ";
}

std::string contactSelect() {
    return "SELECT json_build_object("
           "  'id', ct.id, 'company_id', ct.company_id, 'company_name', c.name, "
           "  'full_name', ct.full_name, 'job_title', ct.job_title, 'email', ct.email, "
           "  'phone', ct.phone, 'locale', ct.locale, 'is_primary', ct.is_primary, "
           "  'notes', ct.notes, 'created_at', iso_utc(ct.created_at), "
           "  'updated_at', iso_utc(ct.updated_at) "
           ")::text "
           "FROM contacts ct JOIN companies c ON c.id = ct.company_id WHERE TRUE ";
}

std::string opportunitySelect() {
    return "SELECT json_build_object("
           "  'id', o.id, 'title', o.title, 'stage', o.stage, "
           "  'estimated_value', o.estimated_value::text, 'currency', o.currency, "
           "  'rooms', o.rooms, 'nights', o.nights, 'expected_close', o.expected_close, "
           "  'lost_reason', o.lost_reason, 'closed_at', iso_utc(o.closed_at), 'notes', o.notes, "
           "  'company', json_build_object('id', oc.id, 'name', oc.name), "
           "  'contact', CASE WHEN oct.id IS NULL THEN NULL ELSE json_build_object("
           "               'id', oct.id, 'full_name', oct.full_name, 'email', oct.email, "
           "               'phone', oct.phone) END, "
           "  'event', CASE WHEN oe.id IS NULL THEN NULL ELSE json_build_object("
           "             'id', oe.id, 'name', oe.name, 'start_date', oe.start_date, "
           "             'city', oe.city) END, "
           "  'lead_id', o.lead_id, 'owner', " + person("ou") + ", "
           "  'created_at', iso_utc(o.created_at), 'updated_at', iso_utc(o.updated_at) "
           ")::text "
           "FROM opportunities o "
           "JOIN companies oc ON oc.id = o.company_id "
           "JOIN users ou ON ou.id = o.owner_id "
           "LEFT JOIN contacts oct ON oct.id = o.contact_id "
           "LEFT JOIN events oe ON oe.id = o.event_id WHERE TRUE ";
}

std::string leadSelect() {
    return "SELECT json_build_object("
           "  'id', l.id, 'company_name', l.company_name, 'contact_name', l.contact_name, "
           "  'contact_title', l.contact_title, 'contact_email', l.contact_email, "
           "  'contact_phone', l.contact_phone, 'country', l.country, 'industry', l.industry, "
           "  'website', l.website, 'source', l.source, 'status', l.status, "
           "  'disqualify_reason', l.disqualify_reason, 'notes', l.notes, "
           "  'event', CASE WHEN le.id IS NULL THEN NULL ELSE json_build_object("
           "             'id', le.id, 'name', le.name, 'start_date', le.start_date, "
           "             'city', le.city) END, "
           "  'owner', " + person("lu") + ", 'created_by', " + person("lc") + ", "
           "  'company_id', l.company_id, 'opportunity_id', l.opportunity_id, "
           "  'converted_at', iso_utc(l.converted_at), "
           "  'next_task_due', (SELECT iso_utc(min(a.due_at)) FROM activities a "
           "                    WHERE a.entity_type = 'lead' AND a.entity_id = l.id "
           "                      AND a.kind = 'task' AND a.done_at IS NULL), "
           "  'created_at', iso_utc(l.created_at), 'updated_at', iso_utc(l.updated_at) "
           ")::text "
           "FROM leads l "
           "LEFT JOIN events le ON le.id = l.event_id "
           "LEFT JOIN users lu ON lu.id = l.owner_id "
           "JOIN users lc ON lc.id = l.created_by WHERE TRUE ";
}

std::string activitySelect() {
    return "SELECT json_build_object("
           "  'id', a.id, 'entity_type', a.entity_type, 'entity_id', a.entity_id, "
           "  'entity_label', CASE a.entity_type "
           "     WHEN 'lead' THEN (SELECT company_name FROM leads WHERE id = a.entity_id) "
           "     WHEN 'company' THEN (SELECT name FROM companies WHERE id = a.entity_id) "
           "     ELSE (SELECT title FROM opportunities WHERE id = a.entity_id) END, "
           "  'kind', a.kind, 'subject', a.subject, 'body', a.body, "
           "  'due_at', iso_utc(a.due_at), 'done_at', iso_utc(a.done_at), "
           "  'overdue', (a.kind = 'task' AND a.done_at IS NULL AND a.due_at < now()), "
           "  'owner', " + person("au") + ", 'created_by', " + person("ac") + ", "
           "  'created_at', iso_utc(a.created_at), 'updated_at', iso_utc(a.updated_at) "
           ")::text "
           "FROM activities a JOIN users au ON au.id = a.owner_id "
           "JOIN users ac ON ac.id = a.created_by WHERE TRUE ";
}

std::string leadScopeSql() {
    return "(" + ownerScopeSql("l.owner_id") +
           " OR l.created_by = $1::uuid OR (l.owner_id IS NULL AND $3::int >= 2))";
}

drogon::Task<Json::Value> fetchCompany(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                       core::Scope scope, const std::string &id) {
    const auto a = scopeArgs(ctx, scope);
    const auto rows = co_await db->execSqlCoro(
        companySelect() + " AND " + ownerScopeSql("c.owner_id") + " AND c.id = $4::uuid",
        a.userId, a.departmentId, a.scope, id);
    if (rows.empty()) {
        throw ApiError::notFound("Company");
    }
    co_return firstJson(rows);
}

drogon::Task<Json::Value> fetchLead(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                    core::Scope scope, const std::string &id) {
    const auto a = scopeArgs(ctx, scope);
    const auto rows = co_await db->execSqlCoro(
        leadSelect() + " AND " + leadScopeSql() + " AND l.id = $4::uuid", a.userId,
        a.departmentId, a.scope, id);
    if (rows.empty()) {
        throw ApiError::notFound("Lead");
    }
    co_return firstJson(rows);
}

drogon::Task<Json::Value> fetchOpportunity(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                           core::Scope scope, const std::string &id) {
    const auto a = scopeArgs(ctx, scope);
    const auto rows = co_await db->execSqlCoro(
        opportunitySelect() + " AND " + ownerScopeSql("o.owner_id") + " AND o.id = $4::uuid",
        a.userId, a.departmentId, a.scope, id);
    if (rows.empty()) {
        throw ApiError::notFound("Opportunity");
    }
    co_return firstJson(rows);
}

}  // namespace erp::http
