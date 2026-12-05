#pragma once

#include <drogon/HttpController.h>

namespace erp::http {

// Booking operations: the booking Sales creates once the client has accepted a quote and paid,
// the rooms it holds at each hotel with the hotel's confirmation, the rooming list of guests,
// and the rooming list export for the hotel. Who may see a booking follows the deal owner,
// plus its assignee.
class BookingsController : public drogon::HttpController<BookingsController> {
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(BookingsController::list, "/api/v1/bookings", drogon::Get);
    ADD_METHOD_TO(BookingsController::create, "/api/v1/bookings", drogon::Post);
    ADD_METHOD_TO(BookingsController::get, "/api/v1/bookings/{id}", drogon::Get);
    ADD_METHOD_TO(BookingsController::update, "/api/v1/bookings/{id}", drogon::Patch);
    ADD_METHOD_TO(BookingsController::roomingList, "/api/v1/bookings/{id}/rooming-list.csv", drogon::Get);
    ADD_METHOD_TO(BookingsController::updateRoom, "/api/v1/bookings/{id}/rooms/{roomId}", drogon::Patch);
    ADD_METHOD_TO(BookingsController::addGuest, "/api/v1/bookings/{id}/guests", drogon::Post);
    ADD_METHOD_TO(BookingsController::importGuests, "/api/v1/bookings/{id}/guests/import", drogon::Post);
    ADD_METHOD_TO(BookingsController::updateGuest, "/api/v1/bookings/{id}/guests/{guestId}", drogon::Patch);
    ADD_METHOD_TO(BookingsController::deleteGuest, "/api/v1/bookings/{id}/guests/{guestId}", drogon::Delete);
    ADD_METHOD_TO(BookingsController::action, "/api/v1/bookings/{id}/{verb}", drogon::Post);
    METHOD_LIST_END

    drogon::Task<drogon::HttpResponsePtr> list(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> create(drogon::HttpRequestPtr req);
    drogon::Task<drogon::HttpResponsePtr> get(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> update(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> roomingList(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> updateRoom(drogon::HttpRequestPtr req, std::string id, std::string roomId);
    drogon::Task<drogon::HttpResponsePtr> addGuest(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> importGuests(drogon::HttpRequestPtr req, std::string id);
    drogon::Task<drogon::HttpResponsePtr> updateGuest(drogon::HttpRequestPtr req, std::string id, std::string guestId);
    drogon::Task<drogon::HttpResponsePtr> deleteGuest(drogon::HttpRequestPtr req, std::string id, std::string guestId);
    drogon::Task<drogon::HttpResponsePtr> action(drogon::HttpRequestPtr req, std::string id, std::string verb);
};

}  // namespace erp::http
