// JSON the server writes stays JSON whatever the names in it hold.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "orchestration/RunManager.h"
#include "services/TemplateService.h"
#include "services/ThresholdService.h"
#include <gtest/gtest.h>
#include <sstream>

namespace {

const std::string kAwkward = "say \"hi\" \\ bye\nnow";

Json::Value parse(const std::string& text) {
    Json::Value value;
    std::string errors;
    std::istringstream in{text};
    EXPECT_TRUE(Json::parseFromStream(Json::CharReaderBuilder{}, in, &value, &errors))
        << errors << " in " << text;
    return value;
}

}  // namespace

class JsonTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
        run = runs.start_run(R"({"modules":[{"module_id":"gpio"}]})", "long_run", "r", "");
        runs.mark_running(run.id);
    }

    zion::Result result() {
        zion::Result r;
        r.run_id = run.id;
        r.module_id = "gpio";
        r.test_id = kAwkward;
        r.mode = "long_run";
        r.status = 2;
        r.severity = 3;
        r.timestamp = "2026-01-01T00:00:00Z";
        r.reason_json = r.monitoring_json = r.event_json = "{}";
        r.metrics_json = R"({"volts":{"type":"double","value":5.0}})";
        return r;
    }

    Json::Value payload(const std::string& kind) {
        const auto rows = zion::db::get_db_client()->execSqlSync(
            "SELECT payload::TEXT FROM notifications WHERE kind=$1", kind.c_str());
        if (rows.empty()) {
            ADD_FAILURE() << "no " << kind << " notification";
            return {};
        }
        return parse(rows[0][0].as<std::string>());
    }

    zion::RunService runs;
    zion::Run run;
};

TEST_F(JsonTest, TemplateDraft) {
    zion::TemplateService templates;
    zion::Template t;
    t.name = kAwkward;
    t.description = kAwkward;
    t.mode = "long_run";
    t.common_config_json = R"({"rate": 2})";
    t.modules_json = R"([{"module_id": "gpio"}])";
    const auto made = templates.create(t, "");

    const auto draft = parse(templates.instantiate_to_json(made.id));
    EXPECT_EQ(draft["name"].asString(), kAwkward + " (copy)");
    EXPECT_EQ(draft["description"].asString(), kAwkward);
    EXPECT_EQ(draft["mode"].asString(), "long_run");
    EXPECT_EQ(draft["common_config"]["rate"].asInt(), 2);
    EXPECT_EQ(draft["modules"][0]["module_id"].asString(), "gpio");
}

TEST_F(JsonTest, ThresholdNotification) {
    zion::ThresholdService thresholds;
    Json::Value limit;
    limit["type"] = "double";
    limit["value"] = 1.0;
    thresholds.create_rule("gpio", kAwkward, "volts", "GT", limit);

    ASSERT_EQ(thresholds.evaluate(result()), 1);
    const auto p = payload("result.threshold_crossed");
    EXPECT_EQ(p["test_id"].asString(), kAwkward);
    EXPECT_EQ(p["metric_key"].asString(), "volts");
    EXPECT_EQ(p["run_id"].asString(), run.id);
}

TEST_F(JsonTest, FailedResultNotification) {
    zion::LogService logs;
    zion::NotificationService notifications{zion::SmtpSettings{}};  // no mail
    zion::orchestration::RunManager manager{runs, logs, notifications};
    manager.on_result(run.id, result());

    const auto p = payload("test.failure");
    EXPECT_EQ(p["test_id"].asString(), kAwkward);
    EXPECT_EQ(p["status"].asString(), "2");
    EXPECT_EQ(p["severity"].asString(), "3");
}
