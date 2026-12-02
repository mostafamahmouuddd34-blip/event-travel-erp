#pragma once

#include <drogon/HttpResponse.h>
#include <drogon/orm/DbClient.h>
#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

namespace erp::http {

// An error that maps directly to an HTTP response: {"error": {"code", "message"}}.
// `code` is a stable machine-readable key; the front end translates it (English/Arabic).
class ApiError : public std::runtime_error {
  public:
    ApiError(drogon::HttpStatusCode status, std::string code, const std::string &message)
        : std::runtime_error(message), status_(status), code_(std::move(code)) {}

    drogon::HttpStatusCode status() const { return status_; }
    const std::string &code() const { return code_; }

    static ApiError badRequest(const std::string &code, const std::string &msg) {
        return {drogon::k400BadRequest, code, msg};
    }
    static ApiError unauthorized() {
        return {drogon::k401Unauthorized, "unauthenticated", "Sign in to continue"};
    }
    static ApiError forbidden(const std::string &permission) {
        return {drogon::k403Forbidden, "forbidden", "Missing permission: " + permission};
    }
    static ApiError notFound(const std::string &what) {
        return {drogon::k404NotFound, "not_found", what + " not found"};
    }

  private:
    drogon::HttpStatusCode status_;
    std::string code_;
};

drogon::HttpResponsePtr jsonResponse(const Json::Value &body,
                                     drogon::HttpStatusCode status = drogon::k200OK);
drogon::HttpResponsePtr errorResponse(drogon::HttpStatusCode status, const std::string &code,
                                      const std::string &message);

// The parsed JSON body, or ApiError 400 when it is missing or malformed.
const Json::Value &requireJsonBody(const drogon::HttpRequestPtr &req);

std::string toJsonString(const Json::Value &value);
Json::Value parseJson(const std::string &text);

// Reads an optional string field; throws 400 when present with the wrong type.
std::optional<std::string> optString(const Json::Value &body, const char *field);
std::string reqString(const Json::Value &body, const char *field);

std::string clientIp(const drogon::HttpRequestPtr &req);

// Rolls a transaction back unless commit() was awaited. Drogon commits a transaction when
// its last reference goes away, so an exception thrown mid-way must roll back explicitly.
class TxGuard {
  public:
    explicit TxGuard(std::shared_ptr<drogon::orm::Transaction> tx) : tx_(std::move(tx)) {}
    TxGuard(const TxGuard &) = delete;
    TxGuard &operator=(const TxGuard &) = delete;
    ~TxGuard() {
        if (!committed_ && tx_) {
            tx_->rollback();
        }
    }
    const std::shared_ptr<drogon::orm::Transaction> &operator->() const { return tx_; }
    const std::shared_ptr<drogon::orm::Transaction> &get() const { return tx_; }

    // Commits and waits for the database to confirm, so the change is durable (and visible
    // to the next request) before the response goes out. Throws if the commit fails.
    drogon::Task<> commit();

  private:
    std::shared_ptr<drogon::orm::Transaction> tx_;
    bool committed_ = false;
};

}  // namespace erp::http
