#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// CRM: client companies and their contacts.
class CrmController : public drogon::HttpController<CrmController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(CrmController::listCompanies, "/api/v1/companies", drogon::Get);
    ADD_METHOD_TO(CrmController::createCompany, "/api/v1/companies", drogon::Post);
    ADD_METHOD_TO(CrmController::getCompany, "/api/v1/companies/{id}", drogon::Get);
    ADD_METHOD_TO(CrmController::updateCompany, "/api/v1/companies/{id}", drogon::Patch);
    ADD_METHOD_TO(CrmController::createContact, "/api/v1/companies/{id}/contacts", drogon::Post);
    ADD_METHOD_TO(CrmController::updateContact, "/api/v1/contacts/{id}", drogon::Patch);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> listCompanies(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> createCompany(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> getCompany(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> updateCompany(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> createContact(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> updateContact(drogon::HttpRequestPtr req, std::string id);
};

}  // namespace erp::http
