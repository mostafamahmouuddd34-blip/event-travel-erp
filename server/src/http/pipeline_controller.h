#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// The sales pipeline: opportunities moving from prospecting to won or lost.
class PipelineController : public drogon::HttpController<PipelineController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(PipelineController::list, "/api/v1/opportunities", drogon::Get);
    ADD_METHOD_TO(PipelineController::create, "/api/v1/opportunities", drogon::Post);
    ADD_METHOD_TO(PipelineController::get, "/api/v1/opportunities/{id}", drogon::Get);
    ADD_METHOD_TO(PipelineController::update, "/api/v1/opportunities/{id}", drogon::Patch);
    ADD_METHOD_TO(PipelineController::summary, "/api/v1/pipeline/summary", drogon::Get);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> summary(drogon::HttpRequestPtr req);
};

}  // namespace erp::http
