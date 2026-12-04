#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// The event calendar: exhibitions and trade shows the agency sells travel for.
class EventsController : public drogon::HttpController<EventsController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(EventsController::list, "/api/v1/events", drogon::Get);
    ADD_METHOD_TO(EventsController::create, "/api/v1/events", drogon::Post);
    ADD_METHOD_TO(EventsController::get, "/api/v1/events/{id}", drogon::Get);
    ADD_METHOD_TO(EventsController::update, "/api/v1/events/{id}", drogon::Patch);
    ADD_METHOD_TO(EventsController::setStatus, "/api/v1/events/{id}/status", drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> setStatus(drogon::HttpRequestPtr req, std::string id);
};

}  // namespace erp::http
