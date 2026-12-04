#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// One call that returns everything the signed-in user's home screen shows. Each section is
// present only when the user holds the permission behind it, and every figure respects scope.
class DashboardController : public drogon::HttpController<DashboardController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(DashboardController::get, "/api/v1/dashboard", drogon::Get);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req);
};

}  // namespace erp::http
