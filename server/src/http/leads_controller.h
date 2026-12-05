#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// Leads: companies that might buy, from research to qualified client. Converting a lead
// creates (or links) the CRM company and contact and opens an opportunity, in one step.
class LeadsController : public drogon::HttpController<LeadsController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(LeadsController::list, "/api/v1/leads", drogon::Get);
    ADD_METHOD_TO(LeadsController::create, "/api/v1/leads", drogon::Post);
    ADD_METHOD_TO(LeadsController::get, "/api/v1/leads/{id}", drogon::Get);
    ADD_METHOD_TO(LeadsController::update, "/api/v1/leads/{id}", drogon::Patch);
    ADD_METHOD_TO(LeadsController::assign, "/api/v1/leads/{id}/assign", drogon::Post);
    ADD_METHOD_TO(LeadsController::convert, "/api/v1/leads/{id}/convert", drogon::Post);
    ADD_METHOD_TO(LeadsController::assignees, "/api/v1/assignees", drogon::Get);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> assign(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> convert(drogon::HttpRequestPtr req, std::string id);
    // People the caller may hand work to: GET /assignees?module=leads|crm|pipeline|bookings
    drogon::Task<drogon::HttpResponsePtr> assignees(drogon::HttpRequestPtr req);
};

}  // namespace erp::http
