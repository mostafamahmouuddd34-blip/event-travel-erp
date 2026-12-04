#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// Price rules (markup, margin floor, discount limit: a default and per-event overrides) and
// the exchange rates quotes convert supplier cost with.
class PricingController : public drogon::HttpController<PricingController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(PricingController::get, "/api/v1/pricing", drogon::Get);
    ADD_METHOD_TO(PricingController::putRule, "/api/v1/pricing/rules", drogon::Put);
    ADD_METHOD_TO(PricingController::deleteRule, "/api/v1/pricing/rules/{eventId}", drogon::Delete);
    ADD_METHOD_TO(PricingController::putRate, "/api/v1/pricing/fx", drogon::Put);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> putRule(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> deleteRule(drogon::HttpRequestPtr req, std::string eventId);
    drogon::Task<drogon::HttpResponsePtr> putRate(drogon::HttpRequestPtr req);
};

}  // namespace erp::http
