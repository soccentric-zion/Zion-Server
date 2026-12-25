// Saving schedules and running them on time. Requires a real PostgreSQL
// instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "orchestration/Scheduler.h"
#include "rest_api/controllers/SchedulesController.h"
#include "services/TemplateService.h"
#include <gtest/gtest.h>

class ScheduleTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        ::setenv("ZION_SESSION_SECRET", "0123456789012345678901234567890123", 1);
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

    for (const char* bad : {"neither", "both", "no template", "bad time", "bad cron"}) {
        Json::Value body;
        body["template_id"] = template_id;
        const std::string what = bad;
        if (what == "both") { body["run_at"] = "2030-01-01T00:00:00Z"; body["cron_expression"] = "* * * * *"; }
        if (what == "no template") { body["template_id"] = "x"; body["cron_expression"] = "* * * * *"; }
        if (what == "bad time") body["run_at"] = "tomorrow-ish";
        if (what == "bad cron") body["cron_expression"] = "every night";
        EXPECT_EQ(post(body)->getStatusCode(), drogon::k422UnprocessableEntity) << what;
    }
}

TEST_F(ScheduleTest, DueSchedulesRunTheirTemplateOnce) {
    zion::RunService runs;
    zion::TargetService targets;
    zion::ModuleRegistry registry;
    registry.load(zion::load_settings().registry_path);
    zion::orchestration::BoardService board{targets, runs, registry};
    zion::orchestration::Scheduler scheduler{schedules, templates, runs, board};
    std::vector<acadia::stream::ServerMessage> sent;

    auto make = [&](const char* cron, const char* run_at) {
        zion::Schedule s;
        s.template_id = template_id;
        s.cron_expression = cron;
        s.run_at = run_at;
        return schedules.create(s, "").id;
    };
    const auto later = make("", "2030-01-01T00:00:00Z");
    scheduler.run_due();
    EXPECT_TRUE(runs.list_runs({}).empty());

    // With no board the run is recorded as failed, once.
    const auto once = make("", "2020-01-01T00:00:00Z");
    scheduler.run_due();
    scheduler.run_due();
    auto made = runs.list_runs({});
    ASSERT_EQ(made.size(), 1u);
    EXPECT_EQ(made[0].status, "failed");
    EXPECT_EQ(made[0].error_message, "conflict: no board is connected");
    EXPECT_TRUE(schedules.get(once).next_run_at.empty());

    board.connect({}, [&sent](const acadia::stream::ServerMessage& m) {
        sent.push_back(m);
        return true;
    });
    const auto repeating = make("*/10 * * * *", "");
    const auto next = schedules.get(repeating).next_run_at;
    scheduler.run_due();
    EXPECT_EQ(runs.list_runs({}).size(), 1u) << "not due before " << next;
    zion::db::get_db_client()->execSqlSync(
        "UPDATE schedules SET next_run_at = NOW() - INTERVAL '1 day' WHERE id = $1::UUID",
        repeating.c_str());
    scheduler.run_due();
    scheduler.run_due();
    ASSERT_EQ(runs.list_runs({}).size(), 2u);
    ASSERT_EQ(sent.size(), 2u);  // ConfigureRun and StartRun
    EXPECT_EQ(sent[0].configure_run().module_id(), "gpio");
    EXPECT_EQ(runs.list_runs({})[0].name, "Scheduled: nightly gpio");
    EXPECT_FALSE(schedules.get(repeating).next_run_at.empty());
    EXPECT_FALSE(schedules.get(later).next_run_at.empty());
}
