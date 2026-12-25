#pragma once
// rest_api/RequestCheck.h — turns down list filters and ids the database cannot read.

#include <drogon/drogon.h>

#include <exception>
#include <functional>

namespace zion::rest {

// The answer for a request with an unreadable limit, offset, time or run_id
// filter (400) or an id in the path that is not one (404), else null.
drogon::HttpResponsePtr check_request(const drogon::HttpRequestPtr& req);

// Answers for an exception no controller caught: 404 for NotFoundError,
// else 500.
void answer_exception(const std::exception& e, const drogon::HttpRequestPtr& req,
                      std::function<void(const drogon::HttpResponsePtr&)>&& cb);

// Applies both to every request. Register after require_login.
void require_readable_requests();

}  // namespace zion::rest
