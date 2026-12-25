// Log lines from the board. Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "services/LogService.h"
#include "services/RunService.h"
#include <gtest/gtest.h>

class BoardLogsTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    }

    static void add(acadia::stream::LogBatch& batch, const std::string& run_id,
                    const std::string& level, const std::string& text) {
        auto* line = batch.add_lines();
        line->set_run_id(run_id);
        line->set_source("kernel");
        line->set_level(level);
        line->set_text(text);
        line->mutable_timestamp()->set_seconds(1'700'000'000);
    }
};

TEST_F(BoardLogsTest, StoredWithTheBoardsTimeAndRun) {
    zion::RunService runs;
    const auto run = runs.start_run("{}", "single_shot", "r", "");
    zion::LogService logs;

    acadia::stream::LogBatch batch;
    add(batch, "_system", "warn", "outside a run");
    add(batch, run.id + "/gpio", "warning", "inside a run");
    add(batch, "11111111-1111-4111-8111-111111111111/gpio", "strange", "of a deleted run");
    ASSERT_NO_THROW(logs.ingest_board_batch(batch));

    zion::LogFilter f;
    EXPECT_EQ(logs.list(f).size(), 3u);
    f.run_id = run.id;
    const auto of_run = logs.list(f);
    ASSERT_EQ(of_run.size(), 1u);
    EXPECT_EQ(of_run[0].message, "inside a run");
    EXPECT_EQ(of_run[0].severity, "warn");
    EXPECT_EQ(of_run[0].timestamp.rfind("2023-11-14", 0), 0u) << of_run[0].timestamp;
}

TEST_F(BoardLogsTest, ABatchSentAgainIsStoredOnce) {
    zion::LogService logs;
    acadia::stream::LogBatch batch;
    batch.set_run_id("_system");
    batch.set_batch_seq(1);
    add(batch, "_system", "info", "once");
    logs.ingest_board_batch(batch);
    logs.ingest_board_batch(batch);
    EXPECT_EQ(logs.list({}).size(), 1u);

    // A flashed board counts from 1 again.
    batch.mutable_lines(0)->mutable_timestamp()->set_seconds(1'800'000'000);
    logs.ingest_board_batch(batch);
    EXPECT_EQ(logs.list({}).size(), 2u);
}
