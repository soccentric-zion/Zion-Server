// The browser lets the Dashboard read a response only with these headers.
#include "rest_api/Cors.h"
#include <gtest/gtest.h>

namespace {

drogon::HttpResponsePtr answer(const std::string& origin,
                               drogon::HttpMethod method = drogon::Get) {
    auto req = drogon::HttpRequest::newHttpRequest();
    req->setMethod(method);
    if (!origin.empty()) req->addHeader("origin", origin);
    auto resp = drogon::HttpResponse::newHttpResponse();
    zion::rest::add_cors_headers(req, resp, {"http://localhost:3000"});
    return resp;
}

}  // namespace

TEST(CorsTest, OnlyConfiguredOrigins) {
    EXPECT_EQ(answer("http://localhost:3000")->getHeader("access-control-allow-origin"),
              "http://localhost:3000");
    EXPECT_EQ(answer("http://elsewhere.test")->getHeader("access-control-allow-origin"), "");
    EXPECT_EQ(answer("")->getHeader("access-control-allow-origin"), "");
}

TEST(CorsTest, Preflight) {
    const auto resp = answer("http://localhost:3000", drogon::Options);
    EXPECT_NE(resp->getHeader("access-control-allow-methods").find("DELETE"), std::string::npos);
    EXPECT_NE(resp->getHeader("access-control-allow-headers").find("Content-Type"),
              std::string::npos);
}
