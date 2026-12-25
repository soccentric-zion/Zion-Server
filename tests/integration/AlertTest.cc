// Alert rules are saved, and results are checked against them.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/AlertsController.h"
#include "services/RunService.h"
#include <gtest/gtest.h>

class AlertTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    }

    static drogon::HttpRequestPtr request(const Json::Value& body) {
        auto req = drogon::HttpRequest::newHttpJsonRequest(body);
        req->setMethod(drogon::Post);
        return req;
    }

    static std::function<void(const drogon::HttpResponsePtr&)> into(drogon::HttpResponsePtr& r) {
        return [&r](const drogon::HttpResponsePtr& got) { r = got; };
    }

    zion::rest::AlertsController api;
    drogon::HttpResponsePtr resp;
};

TEST_F(AlertTest, SavedAndRaisedOncePerRun) {
    Json::Value rule;
    rule["module_id"] = "cpu";
    rule["field_path"] = "metrics.temp_c";
    rule["operator"] = ">";
    rule["threshold"] = 80.5;
    api.create(request(rule), into(resp));
    ASSERT_EQ(resp->getStatusCode(), drogon::k201Created);
    const std::string id = (*resp->getJsonObject())["id"].asString();

    api.list(request({}), into(resp));
    ASSERT_EQ((*resp->getJsonObject())["total"].asInt(), 1);
    EXPECT_EQ((*resp->getJsonObject())["rules"][0]["threshold"].asDouble(), 80.5);

    rule["operator"] = "!=";
    api.create(request(rule), into(resp));
    EXPECT_EQ(resp->getStatusCode(), drogon::k422UnprocessableEntity);

    zion::RunService runs;
    const auto run = runs.start_run("{}", "long_run", "r", "");
    int seq = 0;
    auto measure = [&](double temp) {
        hal::common::TestResult tr;
        tr.set_module_id("cpu");
        tr.set_test_id("t");
        tr.mutable_output()->set_status(hal::common::TEST_STATUS_PASS);
        (*tr.mutable_output()->mutable_metrics())["temp_c"].set_double_value(temp);
        runs.ingest_batch(run.id, "cpu", ++seq, "long_run", {tr});
    };
    auto raised = [] {
        return zion::db::get_db_client()
            ->execSqlSync("SELECT payload::TEXT FROM notifications WHERE kind='alert.raised'");
    };
    measure(70);
    EXPECT_EQ(raised().size(), 0u);
    measure(90);
    measure(95);
    ASSERT_EQ(raised().size(), 1u);
    EXPECT_NE(raised()[0][0].as<std::string>().find(id), std::string::npos);

    Json::Value off;
    off["enabled"] = false;
    api.update(request(off), into(resp), id);
    EXPECT_FALSE((*resp->getJsonObject())["enabled"].asBool());
    api.remove(request({}), into(resp), id);
    api.get(request({}), into(resp), id);
    EXPECT_EQ(resp->getStatusCode(), drogon::k404NotFound);
}
