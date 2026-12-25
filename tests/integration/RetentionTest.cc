// The clean-up follows the saved settings. Requires a real PostgreSQL (TestDb.h).
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "orchestration/RetentionScheduler.h"
#include <gtest/gtest.h>

class RetentionTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    }

    // A run of three results that ended (or not) so many days ago.
    std::string run(int days_ago, const char* status = "completed", bool baseline = false) {
        const auto id = runs.start_run("{}", "long_run", "r", "").id;
        for (int i = 1; i <= 3; ++i) {
            hal::common::TestResult tr;
            tr.set_module_id("gpio");
            tr.set_test_id("t" + std::to_string(i));
            tr.mutable_output()->set_status(hal::common::TEST_STATUS_PASS);
            tr.mutable_timestamp()->set_seconds(1000 + i);
            runs.ingest_batch(id, "gpio", i, "long_run", {tr});
        }
        zion::db::get_db_client()->execSqlSync(
            "UPDATE runs SET status=$1, baseline_flag=$2,"
            " ended_at = NOW() - INTERVAL '1 day' * " + std::to_string(days_ago) +
            " WHERE id=$3::UUID",
            status, baseline, id.c_str());
        return id;
    }

    bool exists(const std::string& id) {
        return !zion::db::get_db_client()
                    ->execSqlSync("SELECT 1 FROM runs WHERE id=$1::UUID", id.c_str())
                    .empty();
    }

    std::string results(const std::string& id) {
        const auto rows = zion::db::get_db_client()->execSqlSync(
            "SELECT string_agg(test_id, ',' ORDER BY test_id) FROM results"
            " WHERE run_id=$1::UUID", id.c_str());
        return rows[0][0].as<std::string>();
    }

    zion::RunService runs;
    zion::SettingsRepository settings;
    zion::RetentionScheduler cleanup{runs};
};

TEST_F(RetentionTest, KeepsRunsAsLongAsSaved) {
    const auto old = run(400);
    const auto recent = run(100);
    const auto baseline = run(400, "completed", true);
    const auto going = run(400, "running");

    settings.set_int("retention_days", 0);
    cleanup.sweep();
    EXPECT_TRUE(exists(old));

    settings.set_int("retention_days", 200);
    cleanup.sweep();
    EXPECT_FALSE(exists(old));
    EXPECT_TRUE(exists(recent));
    EXPECT_TRUE(exists(baseline));
    EXPECT_TRUE(exists(going));
}

TEST_F(RetentionTest, KeepsTheNewestResultsUpToTheLimit) {
    const auto done = run(1);
    const auto baseline = run(1, "completed", true);
    const auto going = run(1, "running");

    cleanup.sweep();
    EXPECT_EQ(results(done), "t1,t2,t3");

    settings.set_int("max_run_results", 2);
    cleanup.sweep();
    EXPECT_EQ(results(done), "t2,t3");
    EXPECT_EQ(results(baseline), "t1,t2,t3");
    EXPECT_EQ(results(going), "t1,t2,t3");
}

TEST_F(RetentionTest, RecordsWhatItDeletes) {
    const auto old = run(400);
    const auto big = run(1);
    settings.set_int("max_run_results", 2);
    cleanup.sweep();

    auto entry = [](const char* action, const std::string& id) {
        const auto rows = zion::db::get_db_client()->execSqlSync(
            "SELECT metadata->>'removed' FROM audit_log"
            " WHERE action=$1 AND target_id=$2 AND user_id IS NULL",
            action, id.c_str());
        if (rows.size() != 1) return std::string{"missing"};
        return rows[0][0].isNull() ? std::string{} : rows[0][0].as<std::string>();
    };
    EXPECT_EQ(entry("run.deleted", old), "");
    EXPECT_EQ(entry("run.results_removed", big), "1");
}
