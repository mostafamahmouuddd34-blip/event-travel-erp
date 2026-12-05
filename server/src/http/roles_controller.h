#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// Roles are editable: each is a named set of permissions with a reach (own, team, department,
// all). Administrators add roles for new jobs, change what a role allows, and remove roles
// nobody holds. The built-in roles can be changed but not removed; the Owner role is fixed.
class RolesController : public drogon::HttpController<RolesController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(RolesController::permissions, "/api/v1/permissions", drogon::Get);
    ADD_METHOD_TO(RolesController::list, "/api/v1/roles", drogon::Get);
    ADD_METHOD_TO(RolesController::create, "/api/v1/roles", drogon::Post);
    ADD_METHOD_TO(RolesController::update, "/api/v1/roles/{code}", drogon::Patch);
    ADD_METHOD_TO(RolesController::remove, "/api/v1/roles/{code}", drogon::Delete);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> permissions(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req, std::string code);
    drogon::Task<drogon::HttpResponsePtr> remove(drogon::HttpRequestPtr req, std::string code);
};

}  // namespace erp::http
