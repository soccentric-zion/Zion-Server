#include "rest_api/Cors.h"

#include <algorithm>

namespace zion::rest {

void add_cors_headers(const drogon::HttpRequestPtr& req,
                      const drogon::HttpResponsePtr& resp,
                      const std::vector<std::string>& origins) {
    const std::string& origin = req->getHeader("origin");
    if (origin.empty()) return;
    const bool allowed = std::any_of(origins.begin(), origins.end(), [&](const auto& o) {
        return o == "*" || o == origin;
    });
    if (!allowed) return;
    resp->addHeader("Access-Control-Allow-Origin", origin);
    resp->addHeader("Vary", "Origin");
    if (req->method() == drogon::Options) {
        resp->addHeader("Access-Control-Allow-Methods",
                        "GET, POST, PUT, PATCH, DELETE, OPTIONS");
        resp->addHeader("Access-Control-Allow-Headers", "Content-Type, Authorization");
        resp->addHeader("Access-Control-Max-Age", "600");
    }
}

void enable_cors(const std::vector<std::string>& origins) {
    auto& app = drogon::app();
    app.registerSyncAdvice(
        [origins](const drogon::HttpRequestPtr& req) -> drogon::HttpResponsePtr {
            if (req->method() != drogon::Options) return nullptr;
            auto resp = drogon::HttpResponse::newHttpResponse();
            resp->setStatusCode(drogon::k204NoContent);
            add_cors_headers(req, resp, origins);
            return resp;
        });
    app.registerPreSendingAdvice(
        [origins](const drogon::HttpRequestPtr& req, const drogon::HttpResponsePtr& resp) {
            add_cors_headers(req, resp, origins);
        });
}

}  // namespace zion::rest
