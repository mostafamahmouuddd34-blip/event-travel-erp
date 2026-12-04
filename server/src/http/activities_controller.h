#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// Activities: calls, emails, meetings, notes and follow-up tasks on a lead, company or
// opportunity. Access follows the record the activity belongs to.
class ActivitiesController : public drogon::HttpController<ActivitiesController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(ActivitiesController::list, "/api/v1/activities", drogon::Get);
    ADD_METHOD_TO(ActivitiesController::myTasks, "/api/v1/activities/tasks", drogon::Get);
    ADD_METHOD_TO(ActivitiesController::create, "/api/v1/activities", drogon::Post);
    ADD_METHOD_TO(ActivitiesController::update, "/api/v1/activities/{id}", drogon::Patch);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> myTasks(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req, std::string id);
};

}  // namespace erp::http
