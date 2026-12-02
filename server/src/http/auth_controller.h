#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

class AuthController : public drogon::HttpController<AuthController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(AuthController::login, "/api/v1/auth/login", drogon::Post);
    ADD_METHOD_TO(AuthController::logout, "/api/v1/auth/logout", drogon::Post);
    ADD_METHOD_TO(AuthController::me, "/api/v1/auth/me", drogon::Get);
    ADD_METHOD_TO(AuthController::updateMe, "/api/v1/auth/me", drogon::Patch);
    ADD_METHOD_TO(AuthController::changePassword, "/api/v1/auth/password", drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> login(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> logout(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> me(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> updateMe(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> changePassword(drogon::HttpRequestPtr req);
};

}  // namespace erp::http
