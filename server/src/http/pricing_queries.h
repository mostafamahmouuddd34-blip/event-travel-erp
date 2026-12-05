#pragma once

// Queries shared by the hotel, pricing and quote controllers. Every select returns one
// json_build_object per row and ends in "WHERE TRUE", so callers append " AND ...".
//
// Cost (supplier rates, quote cost and margin) is always selected and then removed by
// stripCost* for callers without pricing.cost.read, so there is one query shape per record.

#include "core/pricing.h"
#include "http/auth.h"

#include <drogon/orm/DbClient.h>
#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <string>

namespace erp::http {

std::string hotelSelect();
std::string roomBlockSelect();
std::string quoteSelect();
std::string quoteLineSelect();

bool seesCost(const UserContext &ctx);

// Removes supplier cost from a block (net_rate, exposure) or a quote (cost, margin, the
// lines' unit_cost) and adds the margin band in its place.
void stripBlockCost(Json::Value &block);
void decorateQuote(Json::Value &quote, bool withCost);

// The quote with its lines, within the caller's reach at `scope` (on the deal's owner).
drogon::Task<Json::Value> fetchQuote(const drogon::orm::DbClientPtr &db, const UserContext &ctx,
                                     core::Scope scope, const std::string &id);

drogon::Task<Json::Value> fetchRoomBlock(const drogon::orm::DbClientPtr &db, const std::string &id);

// The rule for an event (its own, else the default).
drogon::Task<core::pricing::Rule> ruleForEvent(const drogon::orm::DbClientPtr &db,
                                               const std::string &eventId);

// Recomputes and stores a quote's totals from its lines and discount.
drogon::Task<> recalcQuote(const drogon::orm::DbClientPtr &db, const std::string &quoteId);

// Basis points from a percent string such as "12.50" (1250).
int percentBp(const std::string &percent);

}  // namespace erp::http
