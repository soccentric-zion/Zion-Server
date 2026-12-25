#include "rest_api/controllers/HealthController.h"
#include <gtest/gtest.h>
#include <json/json.h>
#include <sstream>
#include <string>
#include <vector>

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

TEST(OpenApiTest, DocumentsTheStatusCodesSent) {
    zion::rest::HealthController api;
    drogon::HttpResponsePtr resp;
    api.openapi(drogon::HttpRequest::newHttpRequest(),
                [&resp](const drogon::HttpResponsePtr& r) { resp = r; });
    std::istringstream body{std::string{resp->getBody()}};
    Json::Value doc;
    std::string errs;
    ASSERT_TRUE(Json::parseFromStream(Json::CharReaderBuilder{}, body, &doc, &errs)) << errs;

    // The success code and the refusals of the operations that had them wrong.
    const std::vector<std::pair<std::string, std::string>> expected{
        {"post /auth/login", "200 400 401"},         {"post /auth/logout", "200 401"},
        {"patch /auth/password", "200 400 401 403 422"},
        {"post /auth/tokens", "200 401"},        {"delete /auth/tokens/{id}", "200 401 404"},
        {"get /target", "200 401 404"},          {"delete /target", "200 401 404"},
        {"post /runs", "201 401 404 409 422"},   {"delete /runs/{id}", "200 401 404"},
        {"post /runs/{id}/cancel", "200 401 404 409"},
        {"post /runs/{id}/pause", "200 401 404 409"},
        {"post /runs/{id}/resume", "200 401 404 409"},
        {"post /runs/{id}/rerun", "201 401 404 409 422"},
        {"delete /logs/bookmarks/{id}", "200 401 404"},
        {"delete /configs/{id}", "200 401 404"}, {"delete /schedules/{id}", "200 401 404"},
        {"delete /templates/{id}", "200 401 404"},
        {"post /templates/{id}/instantiate", "200 401 404"},
        {"post /alerts", "201 400 401 422"},     {"put /alerts/{id}", "200 400 401 404 422"},
        {"delete /alerts/{id}", "200 401 404"},  {"post /backup", "200 401 500"}};
    for (const auto& [operation, codes] : expected) {
        const auto space = operation.find(' ');
        const auto& responses = doc["paths"][operation.substr(space + 1)]
                                   [operation.substr(0, space)]["responses"];
        std::string listed;
        for (const auto& code : responses.getMemberNames()) {
            listed += (listed.empty() ? "" : " ") + code;
        }
        EXPECT_EQ(listed, codes) << operation;
    }
}
