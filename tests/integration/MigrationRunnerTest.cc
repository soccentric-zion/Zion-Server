// tests/integration/MigrationRunnerTest.cc
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include <drogon/drogon.h>
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

class MigrationRunnerTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        migrations_dir_ = std::filesystem::temp_directory_path() / "zion_test_migrations";
        std::filesystem::remove_all(migrations_dir_);
        std::filesystem::create_directories(migrations_dir_);
    }

    void TearDown() override {
        if (!migrations_dir_.empty()) std::filesystem::remove_all(migrations_dir_);
    }

    void write(const std::string& name, const std::string& sql) {
        std::ofstream f{migrations_dir_ / name};
        f << sql;
    }

    static std::set<std::string> tables() {
        std::set<std::string> out;
        auto rows = zion::db::get_db_client()->execSqlSync(
            "SELECT tablename FROM pg_tables WHERE schemaname='public'");
        for (const auto& r : rows) out.insert(r["tablename"].as<std::string>());
        return out;
    }

    std::filesystem::path migrations_dir_;
};

TEST_F(MigrationRunnerTest, EmptyDatabaseGetsAllTables) {
    zion::db::MigrationRunner runner{ZION_MIGRATIONS_DIR};
    runner.run();
    // Second run should be idempotent.
    runner.run();

    const std::set<std::string> expected{
        "schema_migrations", "users", "api_tokens", "board", "test_configs",
        "templates", "runs", "schedules", "results", "log_entries",
        "log_bookmarks", "saved_log_views", "run_modules", "result_batches", "log_batches", "ota_upgrades", "audit_log",
        "notifications", "alert_rules", "app_settings", "run_summaries",
        "thresholds"};
    EXPECT_EQ(tables(), expected);
}

TEST_F(MigrationRunnerTest, FailedFileLeavesNothingBehind) {
    write("0001_bad.sql",
          "BEGIN;\n"
          "-- first\n"
          "CREATE TABLE half_done (id INT);\n"
          "-- second\n"
          "CREATE TABLE broken (;\n"
          "COMMIT;\n");
    zion::db::MigrationRunner runner{migrations_dir_.string()};
    EXPECT_THROW(runner.run(), std::runtime_error);
    EXPECT_EQ(tables(), std::set<std::string>{"schema_migrations"});
}

TEST(MigrationRunnerMissingTest, NothingToApplyIsAnError) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    EXPECT_THROW(zion::db::MigrationRunner{"/nonexistent"}.run(), std::runtime_error);
    EXPECT_THROW(zion::db::MigrationRunner{ZION_MIGRATIONS_DIR "/../src"}.run(),
                 std::runtime_error);
}
