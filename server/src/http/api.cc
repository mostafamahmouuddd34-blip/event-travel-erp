#include "http/api.h"

#include <sstream>

namespace erp::http {

drogon::HttpResponsePtr jsonResponse(const Json::Value &body, drogon::HttpStatusCode status) {
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(status);
    resp->addHeader("Cache-Control", "no-store");
    return resp;
}

drogon::HttpResponsePtr errorResponse(drogon::HttpStatusCode status, const std::string &code,
                                      const std::string &message) {
    Json::Value body;
    body["error"]["code"] = code;
    body["error"]["message"] = message;
    return jsonResponse(body, status);
}

const Json::Value &requireJsonBody(const drogon::HttpRequestPtr &req) {
    const auto &json = req->getJsonObject();
    if (!json || !json->isObject()) {
        throw ApiError::badRequest("invalid_json", "Request body must be a JSON object");
    }
    return *json;
}

std::string toJsonString(const Json::Value &value) {
    Json::StreamWriterBuilder builder;
    builder["indentation"] = "";
    return Json::writeString(builder, value);
}

Json::Value parseJson(const std::string &text) {
    Json::Value out;
    Json::CharReaderBuilder builder;
    std::string errors;
    std::istringstream in(text);
    if (!Json::parseFromStream(builder, in, &out, &errors)) {
        return Json::Value(Json::nullValue);
    }
    return out;
}

std::optional<std::string> optString(const Json::Value &body, const char *field) {
    if (!body.isMember(field) || body[field].isNull()) {
        return std::nullopt;
    }
    if (!body[field].isString()) {
        throw ApiError::badRequest("invalid_field", std::string(field) + " must be a string");
    }
    return body[field].asString();
}

std::string reqString(const Json::Value &body, const char *field) {
    auto value = optString(body, field);
    if (!value || value->empty()) {
        throw ApiError::badRequest("missing_field", std::string(field) + " is required");
    }
    return *value;
}

namespace {
struct CommitAwaiter : drogon::CallbackAwaiter<bool> {
    explicit CommitAwaiter(std::shared_ptr<drogon::orm::Transaction> tx) : tx_(std::move(tx)) {}
    void await_suspend(std::coroutine_handle<> handle) {
        tx_->setCommitCallback([this, handle](bool ok) {
            setValue(ok);
            handle.resume();
        });
        tx_.reset();  // releasing the last reference makes Drogon send COMMIT
    }
    std::shared_ptr<drogon::orm::Transaction> tx_;
};
}  // namespace

drogon::Task<> TxGuard::commit() {
    committed_ = true;
    const bool ok = co_await CommitAwaiter(std::move(tx_));
    if (!ok) {
        throw std::runtime_error("transaction commit failed");
    }
}

std::string clientIp(const drogon::HttpRequestPtr &req) { return req->peerAddr().toIp(); }

}  // namespace erp::http
