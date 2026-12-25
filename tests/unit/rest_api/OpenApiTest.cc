#include "rest_api/controllers/HealthController.h"
#include <gtest/gtest.h>
#include <json/json.h>
#include <sstream>
#include <string>

TEST(OpenApiTest, ReturnsAValidDocument) {
    zion::rest::HealthController api;
    drogon::HttpResponsePtr resp;
    api.openapi(drogon::HttpRequest::newHttpRequest(),
                [&resp](const drogon::HttpResponsePtr& r) { resp = r; });
    ASSERT_TRUE(resp);

    std::istringstream body{std::string{resp->getBody()}};
    Json::Value doc;
    std::string errs;
    ASSERT_TRUE(Json::parseFromStream(Json::CharReaderBuilder{}, body, &doc, &errs)) << errs;
    EXPECT_EQ(doc["openapi"].asString(), "3.1.0");
    EXPECT_FALSE(doc["info"]["version"].asString().empty());
    EXPECT_TRUE(doc["paths"].isMember("/runs"));
}

TEST(OpenApiTest, DescribesTheRefusals) {
    zion::rest::HealthController api;
    drogon::HttpResponsePtr resp;
    api.openapi(drogon::HttpRequest::newHttpRequest(),
                [&resp](const drogon::HttpResponsePtr& r) { resp = r; });
    std::istringstream body{std::string{resp->getBody()}};
    Json::Value doc;
    std::string errs;
    ASSERT_TRUE(Json::parseFromStream(Json::CharReaderBuilder{}, body, &doc, &errs)) << errs;
    const auto& paths = doc["paths"];

    for (const auto& path : paths.getMemberNames()) {
        if (path.find('{') == std::string::npos) continue;  // every id can be unknown
        for (const auto& method : paths[path].getMemberNames()) {
            if (path.ends_with("/trend") || path.ends_with("/distribution")) continue;
            EXPECT_TRUE(paths[path][method]["responses"].isMember("404")) << method << " " << path;
        }
    }
    for (const char* path : {"/runs", "/runs/{id}/results", "/logs", "/logs/search",
                             "/runs/{id}/logs", "/modules/{id}/trend"}) {
        EXPECT_TRUE(paths[path]["get"]["responses"].isMember("400")) << path;
    }
    EXPECT_TRUE(paths["/logs/bookmarks"]["post"]["responses"].isMember("400"));
    EXPECT_TRUE(paths["/logs/bookmarks"]["post"]["responses"].isMember("404"));
    EXPECT_TRUE(paths["/logs/bookmarks"]["post"]["responses"].isMember("409"));
    EXPECT_TRUE(paths["/schedules"]["post"]["responses"].isMember("422"));
    EXPECT_TRUE(paths["/schedules/{id}"]["put"]["responses"].isMember("422"));
}
