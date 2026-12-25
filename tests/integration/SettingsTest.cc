// Retention settings are kept. Requires a real PostgreSQL instance (TestDb.h).
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/SettingsController.h"
#include <gtest/gtest.h>

TEST(SettingsTest, RetentionIsSaved) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    zion::rest::SettingsController api;
    drogon::HttpResponsePtr resp;
    auto into = [&resp](const drogon::HttpResponsePtr& r) { resp = r; };

    Json::Value body;
    body["retention_days"] = 7;
    body["max_run_results"] = 1234;
    api.put_retention(drogon::HttpRequest::newHttpJsonRequest(body), into);
    ASSERT_EQ(resp->getStatusCode(), drogon::k200OK);
    api.get_retention(drogon::HttpRequest::newHttpRequest(), into);
    EXPECT_EQ((*resp->getJsonObject())["retention_days"].asInt(), 7);
    EXPECT_EQ((*resp->getJsonObject())["max_run_results"].asInt(), 1234);

    body["retention_days"] = "a week";
    api.put_retention(drogon::HttpRequest::newHttpJsonRequest(body), into);
    EXPECT_EQ(resp->getStatusCode(), drogon::k422UnprocessableEntity);
}
