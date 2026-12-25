// The backup holds the data. Requires a real PostgreSQL instance (TestDb.h) and
// pg_dump.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/BackupController.h"
#include <gtest/gtest.h>
#include <cstdlib>

namespace {
std::string env(const char* name, const char* fallback) {
    const char* v = std::getenv(name);
    return v ? v : fallback;
}
}  // namespace

TEST(BackupTest, DumpsTheDatabase) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    zion::db::get_db_client()->execSqlSync(
        "INSERT INTO users (username, password_hash) VALUES ('in the backup', 'x')");

    zion::DbSettings db;
    db.host = env("ZION_TEST_DB_HOST", "localhost");
    db.port = static_cast<uint16_t>(std::stoi(env("ZION_TEST_DB_PORT", "5432")));
    db.name = env("ZION_TEST_DB_NAME", "zion");
    db.user = env("ZION_TEST_DB_USER", "zion");
    db.password = env("ZION_TEST_DB_PASSWORD", "");

    drogon::HttpResponsePtr resp;
    zion::rest::BackupController api{db};
    api.backup(drogon::HttpRequest::newHttpRequest(),
               [&resp](const drogon::HttpResponsePtr& r) { resp = r; });
    ASSERT_EQ(resp->getStatusCode(), drogon::k200OK) << resp->getBody();
    EXPECT_NE(std::string{resp->getBody()}.find("in the backup"), std::string::npos);
    EXPECT_NE(resp->getHeader("content-disposition").find("zion-backup-"), std::string::npos);
}
