// Every list query must work with no filters, one filter and all of them.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "repositories/AuditRepository.h"
#include "repositories/LogRepository.h"
#include "repositories/ResultRepository.h"
#include "repositories/RunRepository.h"
#include <gtest/gtest.h>
#include <string>

namespace {

constexpr const char* kUser = "00000000-0000-0000-0000-000000000001";
constexpr const char* kRun  = "00000000-0000-0000-0000-000000000002";
constexpr const char* kPast   = "2000-01-01";
constexpr const char* kFuture = "2999-01-01";

class ListFilterTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
        auto db = zion::db::get_db_client();
        const std::string user = std::string{"'"} + kUser + "'";
        const std::string run  = std::string{"'"} + kRun + "'";
        db->execSqlSync("INSERT INTO users (id, username, password_hash) VALUES (" +
                        user + ", 'u', 'h')");
        db->execSqlSync("INSERT INTO runs (id, name, mode, status, started_at) VALUES (" +
                        run + ", 'alpha', 'single_shot', 'running', NOW())");
        db->execSqlSync("INSERT INTO runs (name, mode, status) VALUES"
                        " ('beta', 'monitoring', 'queued')");
        db->execSqlSync("INSERT INTO log_entries (source, severity, message, run_id) VALUES"
                        " ('kernel', 'error', 'disk failed', " + run + "),"
                        " ('app', 'info', 'started', NULL)");
        db->execSqlSync("INSERT INTO audit_log (user_id, action, target_type) VALUES (" +
                        user + ", 'run.created', 'run'), (NULL, 'auth.login', 'user')");
        db->execSqlSync("INSERT INTO results (run_id, module_id, test_id, status, severity)"
                        " VALUES (" + run + ", 'cpu', 't1', 1, 1), (" +
                        run + ", 'gpio', 't2', 2, 3)");
    }
};

TEST_F(ListFilterTest, Runs) {
    zion::RunRepository repo;
    zion::RunFilter f;
    EXPECT_EQ(repo.list(f).size(), 2u);
    f.status = "running";
    EXPECT_EQ(repo.list(f).size(), 1u);
    f.mode = "single_shot";
    f.from_ts = kPast;
    f.to_ts = kFuture;
    f.search = "alph";
    EXPECT_EQ(repo.list(f).size(), 1u);
}

TEST_F(ListFilterTest, Logs) {
    zion::LogRepository repo;
    zion::LogFilter f;
    EXPECT_EQ(repo.list(f).size(), 2u);
    f.source = "kernel";
    EXPECT_EQ(repo.list(f).size(), 1u);
    f.severity = "error";
    f.from_ts = kPast;
    f.to_ts = kFuture;
    f.run_id = kRun;
    f.query = "disk";
    EXPECT_EQ(repo.list(f).size(), 1u);
}

TEST_F(ListFilterTest, LogCountMatchesTheFilters) {
    zion::LogRepository repo;
    zion::LogFilter f;
    EXPECT_EQ(repo.count(f), 2);
    f.source = "kernel";
    EXPECT_EQ(repo.count(f), 1);
    f.source = "nothing";
    f.limit = 1;
    EXPECT_EQ(repo.count(f), 0);
}

TEST_F(ListFilterTest, Audit) {
    zion::AuditRepository repo;
    zion::AuditFilter f;
    EXPECT_EQ(repo.list(f).size(), 2u);
    f.action = "run.created";
    EXPECT_EQ(repo.list(f).size(), 1u);
    f.user_id = kUser;
    f.target_type = "run";
    f.from_ts = kPast;
    f.to_ts = kFuture;
    EXPECT_EQ(repo.list(f).size(), 1u);
}

// Results are always filtered by run, so "no filters" is the run id alone.
TEST_F(ListFilterTest, Results) {
    zion::ResultRepository repo;
    zion::ResultFilter f;
    f.run_id = kRun;
    EXPECT_EQ(repo.list(f).size(), 2u);
    f.module_id = "cpu";
    EXPECT_EQ(repo.list(f).size(), 1u);
    f.test_id = "t1";
    f.statuses = {1, 2};
    f.severities = {1, 3};
    f.since = kPast;
    f.until = kFuture;
    EXPECT_EQ(repo.list(f).size(), 1u);
}

}  // namespace
