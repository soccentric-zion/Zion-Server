// Saving schedules and running them on time. Requires a real PostgreSQL
// instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/SchedulesController.h"
#include "services/TemplateService.h"
#include <gtest/gtest.h>

class ScheduleTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
        zion::Template t;
        t.name = "nightly gpio";
        t.mode = "single_shot";
        t.modules_json = R"([{"module_id":"gpio"}])";
        template_id = templates.create(t, "").id;
    }

    drogon::HttpResponsePtr post(const Json::Value& body) {
        auto req = drogon::HttpRequest::newHttpJsonRequest(body);
        req->setMethod(drogon::Post);
        drogon::HttpResponsePtr out;
        zion::rest::SchedulesController{schedules}.create(
            req, [&out](const drogon::HttpResponsePtr& r) { out = r; });
        return out;
    }

    zion::TemplateService templates;
    zion::ScheduleService schedules;
    std::string template_id;
};

TEST_F(ScheduleTest, Saving) {
    Json::Value once;
    once["template_id"] = template_id;
    once["run_at"] = "2030-01-02T03:04:00Z";
    auto saved = post(once);
    ASSERT_EQ(saved->getStatusCode(), drogon::k201Created);
    EXPECT_EQ((*saved->getJsonObject())["next_run_at"].asString().rfind("2030-01-02", 0), 0u);

    Json::Value repeating;
    repeating["template_id"] = template_id;
    repeating["cron_expression"] = "30 2 * * *";
    EXPECT_EQ(post(repeating)->getStatusCode(), drogon::k201Created);

    for (const char* bad : {"neither", "both", "no template", "bad time"}) {
        Json::Value body;
        body["template_id"] = template_id;
        const std::string what = bad;
        if (what == "both") { body["run_at"] = "2030-01-01T00:00:00Z"; body["cron_expression"] = "* * * * *"; }
        if (what == "no template") { body["template_id"] = "x"; body["cron_expression"] = "* * * * *"; }
        if (what == "bad time") body["run_at"] = "tomorrow-ish";
        EXPECT_EQ(post(body)->getStatusCode(), drogon::k422UnprocessableEntity) << what;
    }
}
