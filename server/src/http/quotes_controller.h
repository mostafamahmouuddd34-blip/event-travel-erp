#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// Quotes on a deal: rooms from contracted blocks and extra services, priced from the price
// rules, held for approval when the discount or margin is outside them, then sent, accepted
// (rooms count as sold, the deal is won) or declined, and revised into a new version.
class QuotesController : public drogon::HttpController<QuotesController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(QuotesController::list, "/api/v1/quotes", drogon::Get);
    ADD_METHOD_TO(QuotesController::create, "/api/v1/quotes", drogon::Post);
    ADD_METHOD_TO(QuotesController::get, "/api/v1/quotes/{id}", drogon::Get);
    ADD_METHOD_TO(QuotesController::update, "/api/v1/quotes/{id}", drogon::Patch);
    ADD_METHOD_TO(QuotesController::addLine, "/api/v1/quotes/{id}/lines", drogon::Post);
    ADD_METHOD_TO(QuotesController::updateLine, "/api/v1/quotes/{id}/lines/{lineId}", drogon::Patch);
    ADD_METHOD_TO(QuotesController::deleteLine, "/api/v1/quotes/{id}/lines/{lineId}", drogon::Delete);
    ADD_METHOD_TO(QuotesController::action, "/api/v1/quotes/{id}/{verb}", drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> addLine(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> updateLine(drogon::HttpRequestPtr req, std::string id,
                                                     std::string lineId);
    drogon::Task<drogon::HttpResponsePtr> deleteLine(drogon::HttpRequestPtr req, std::string id,
                                                     std::string lineId);
    // submit, reopen, approve, reject, send, accept, decline, revise
    drogon::Task<drogon::HttpResponsePtr> action(drogon::HttpRequestPtr req, std::string id,
                                                 std::string verb);
};

}  // namespace erp::http
