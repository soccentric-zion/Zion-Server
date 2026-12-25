#include "rest_api/Auth.h"

#include <json/json.h>
#include <spdlog/spdlog.h>

namespace zion::rest {

namespace {

bool is_public(const std::string& path) {
    return path == "/api/v1/health" || path == "/api/v1/openapi.json" ||
           path == "/api/v1/auth/login";
}

bool takes_query_token(const std::string& path) {
    if (path.rfind("/api/v1/runs/", 0) != 0) return false;
    for (const std::string end : {"/stream", "/logs/tail", "/export", "/report"}) {
        if (path.size() > end.size() &&
            path.compare(path.size() - end.size(), end.size(), end) == 0) {
            return true;
        }
    }
    return false;
}

drogon::HttpResponsePtr answer(drogon::HttpStatusCode code, const char* message) {
    Json::Value body;
    body["error"] = message;
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(code);
    return resp;
}

}  // namespace

std::string request_token(const drogon::HttpRequestPtr& req) {
    const std::string& header = req->getHeader("authorization");
    if (header.rfind("Bearer ", 0) == 0) return header.substr(7);
    if (req->method() == drogon::Get && takes_query_token(req->path())) {
        return req->getParameter("access_token");
    }
    return "";
}

drogon::HttpResponsePtr check_login(const drogon::HttpRequestPtr& req, AuthService& auth) {
    if (is_public(req->path())) return nullptr;
    const std::string token = request_token(req);
    if (!token.empty()) {
        try {
            if (const auto user_id = auth.authenticate_token(token)) {
                req->getAttributes()->insert("user_id", *user_id);
                return nullptr;
            }
        } catch (const std::exception& e) {
            spdlog::error("auth: cannot check a token: {}", e.what());
            return answer(drogon::k500InternalServerError, "cannot check the login");
        }
    }
    return answer(drogon::k401Unauthorized, "login required");
}

void require_login(AuthService& auth) {
    drogon::app().registerPreHandlingAdvice(
        [&auth](const drogon::HttpRequestPtr& req, drogon::AdviceCallback&& refuse,
                drogon::AdviceChainCallback&& go_on) {
            if (auto resp = check_login(req, auth)) {
                refuse(resp);
            } else {
                go_on();
            }
        });
}

}  // namespace zion::rest
