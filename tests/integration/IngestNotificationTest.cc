// The notifications a result from the board raises. Requires a real PostgreSQL
// instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "orchestration/BoardService.h"
#include "services/ThresholdService.h"
#include <gtest/gtest.h>

class IngestNotificationTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
        run = runs.start_run(R"({"modules":[{"module_id":"gpio"}]})", "long_run", "r", "");
        runs.mark_running(run.id);

        Json::Value limit;
        limit["type"] = "double";
        limit["value"] = 1.0;
        zion::ThresholdService{}.create_rule("gpio", "t", "volts", "GT", limit);
    }

    void send(int seq, hal::common::TestStatus status, hal::common::TestSeverity severity,
              double volts) {
        acadia::stream::TestResultBatch batch;
        batch.set_run_id(run.id + "/gpio");
        batch.set_batch_seq(seq);
        batch.set_module_id("gpio");
        batch.set_mode(hal::common::SINGLE_SHOT);
        hal::common::TestResult result;
        result.set_module_id("gpio");
        result.set_test_id("t");
        result.mutable_output()->set_status(status);
        result.mutable_output()->set_severity(severity);
        (*result.mutable_output()->mutable_metrics())["volts"].set_double_value(volts);
        batch.add_samples()->mutable_payload()->PackFrom(result);
        ASSERT_TRUE(board.on_result_batch(batch));
    }

    static int count(const std::string& kind) {
        return zion::db::get_db_client()
            ->execSqlSync("SELECT COUNT(*) FROM notifications WHERE kind=$1", kind.c_str())[0][0]
            .as<int>();
    }

    zion::TargetService targets;
    zion::RunService runs;
    zion::ModuleRegistry registry;
    zion::orchestration::BoardService board{targets, runs, registry};
    zion::Run run;
};

TEST_F(IngestNotificationTest, OncePerResultEvenWhenSentAgain) {
    for (int i = 0; i < 2; ++i) {
        send(1, hal::common::TEST_STATUS_FAIL, hal::common::TEST_SEVERITY_CRITICAL, 5.0);
    }
    EXPECT_EQ(count("result.threshold_crossed"), 1);
    EXPECT_EQ(count("test.failure"), 1);
    EXPECT_EQ(count("test.warning"), 0);

    send(2, hal::common::TEST_STATUS_FAIL, hal::common::TEST_SEVERITY_WARNING, 0.5);
    EXPECT_EQ(count("result.threshold_crossed"), 1);
    EXPECT_EQ(count("test.failure"), 1);
    EXPECT_EQ(count("test.warning"), 1);
}

TEST_F(IngestNotificationTest, NothingForAPass) {
    send(1, hal::common::TEST_STATUS_PASS, hal::common::TEST_SEVERITY_INFO, 0.5);
    EXPECT_EQ(count("result.threshold_crossed"), 0);
    EXPECT_EQ(count("test.failure"), 0);
    EXPECT_EQ(count("test.warning"), 0);
}

TEST_F(IngestNotificationTest, OnePerFailingTestInARun) {
    for (int seq = 1; seq <= 3; ++seq) {
        send(seq, hal::common::TEST_STATUS_FAIL, hal::common::TEST_SEVERITY_CRITICAL, 5.0);
    }
    EXPECT_EQ(count("test.failure"), 1);
    EXPECT_EQ(count("result.threshold_crossed"), 1);

    // A new run of the same test notifies again.
    runs.complete_run(run.id, "failed");
    run = runs.start_run(R"({"modules":[{"module_id":"gpio"}]})", "long_run", "again", "");
    runs.mark_running(run.id);
    send(1, hal::common::TEST_STATUS_FAIL, hal::common::TEST_SEVERITY_CRITICAL, 5.0);
    EXPECT_EQ(count("test.failure"), 2);
    EXPECT_EQ(count("result.threshold_crossed"), 2);
}
