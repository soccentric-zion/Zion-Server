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
