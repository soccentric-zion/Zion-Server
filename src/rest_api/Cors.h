#pragma once
// rest_api/Cors.h — let pages from the configured origins (the Dashboard) call
// the API from the browser.

#include <drogon/drogon.h>

#include <string>
#include <vector>

namespace zion::rest {

// Adds the CORS headers if the request's Origin is allowed ("*" allows all).
// Credentials are not allowed; the Dashboard sends none.
void add_cors_headers(const drogon::HttpRequestPtr& req,
                      const drogon::HttpResponsePtr& resp,
                      const std::vector<std::string>& origins);

// Adds the headers to every response and answers preflight requests.
void enable_cors(const std::vector<std::string>& origins);

}  // namespace zion::rest
