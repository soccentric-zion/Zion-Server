// Configs and templates take the same mode names as runs, and rows stored
// under the old names are renamed. Requires a real PostgreSQL, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "repositories/TemplateRepository.h"
#include "repositories/TestConfigRepository.h"
#include "util/ModeName.h"
#include <gtest/gtest.h>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

class ModeNamesTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
    }
};

TEST_F(ModeNamesTest, EveryRunModeCanBeSaved) {
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    for (const char* mode : zion::util::kModeNames) {
        zion::TestConfig c;
        c.name = "c";
        c.mode = mode;
        EXPECT_NO_THROW(zion::TestConfigRepository{}.create(c)) << mode;
        zion::Template t;
        t.name = "t";
        t.mode = mode;
        EXPECT_NO_THROW(zion::TemplateRepository{}.create(t)) << mode;
    }
}

TEST_F(ModeNamesTest, OldNamesAreRenamed) {
    const auto old_dir = fs::temp_directory_path() / "zion_old_migrations";
    fs::remove_all(old_dir);
    fs::create_directories(old_dir);
    for (const auto& f : fs::directory_iterator(ZION_MIGRATIONS_DIR)) {
        if (f.path().filename().string() < "0011") {
            fs::copy_file(f.path(), old_dir / f.path().filename());
        }
    }
    zion::db::MigrationRunner{old_dir.string()}.run();
    auto db = zion::db::get_db_client();
    db->execSqlSync("INSERT INTO test_configs (name, mode) VALUES ('a', 'long_term')");
    db->execSqlSync("INSERT INTO templates (name, mode) VALUES ('b', 'event_based')");

    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    EXPECT_EQ(db->execSqlSync("SELECT mode FROM test_configs")[0][0].as<std::string>(), "long_run");
    EXPECT_EQ(db->execSqlSync("SELECT mode FROM templates")[0][0].as<std::string>(), "event");
    fs::remove_all(old_dir);
}
