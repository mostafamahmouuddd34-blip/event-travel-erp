#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

class AdminController : public drogon::HttpController<AdminController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(AdminController::health, "/api/v1/health", drogon::Get);
    ADD_METHOD_TO(AdminController::departments, "/api/v1/departments", drogon::Get);
    ADD_METHOD_TO(AdminController::roles, "/api/v1/roles", drogon::Get);
    ADD_METHOD_TO(AdminController::audit, "/api/v1/audit", drogon::Get);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> health(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> departments(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> roles(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> audit(drogon::HttpRequestPtr req);
};

}  // namespace erp::http
