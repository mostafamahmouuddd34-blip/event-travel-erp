#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// Hotel sourcing: the hotels the agency works with and the room blocks contracted there for
// each event, with pickup (rooms sold and held) and the attrition exposure.
class HotelsController : public drogon::HttpController<HotelsController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(HotelsController::listHotels, "/api/v1/hotels", drogon::Get);
    ADD_METHOD_TO(HotelsController::createHotel, "/api/v1/hotels", drogon::Post);
    ADD_METHOD_TO(HotelsController::getHotel, "/api/v1/hotels/{id}", drogon::Get);
    ADD_METHOD_TO(HotelsController::updateHotel, "/api/v1/hotels/{id}", drogon::Patch);
    ADD_METHOD_TO(HotelsController::listBlocks, "/api/v1/room-blocks", drogon::Get);
    ADD_METHOD_TO(HotelsController::createBlock, "/api/v1/room-blocks", drogon::Post);
    ADD_METHOD_TO(HotelsController::getBlock, "/api/v1/room-blocks/{id}", drogon::Get);
    ADD_METHOD_TO(HotelsController::updateBlock, "/api/v1/room-blocks/{id}", drogon::Patch);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> listHotels(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> createHotel(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> getHotel(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> updateHotel(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> listBlocks(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> createBlock(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> getBlock(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> updateBlock(drogon::HttpRequestPtr req, std::string id);
};

}  // namespace erp::http
