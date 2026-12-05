#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

class UsersController : public drogon::HttpController<UsersController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(UsersController::list, "/api/v1/users", drogon::Get);
    ADD_METHOD_TO(UsersController::create, "/api/v1/users", drogon::Post);
    ADD_METHOD_TO(UsersController::get, "/api/v1/users/{id}", drogon::Get);
    ADD_METHOD_TO(UsersController::update, "/api/v1/users/{id}", drogon::Patch);
    ADD_METHOD_TO(UsersController::resetPassword, "/api/v1/users/{id}/reset-password", drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> resetPassword(drogon::HttpRequestPtr req, std::string id);
};

}  // namespace erp::http
