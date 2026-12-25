// Only its owner revokes a token. Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "services/AuthService.h"
#include "util/Errors.h"
#include <gtest/gtest.h>

TEST(TokenOwnerTest, AnotherUsersTokenIsNotFound) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    auto db = zion::db::get_db_client();
    const auto user = [&db](const char* name) {
        return db->execSqlSync("INSERT INTO users (username, password_hash) VALUES ($1, 'x') "
                               "RETURNING id", name)[0][0].as<std::string>();
    };
    const auto ann = user("ann");
    const auto bob = user("bob");
    zion::AuthService auth{zion::AuthSettings{}};
    const auto id = auth.create_api_token(ann, "ci").first.id;

    EXPECT_THROW(auth.revoke_token(id, bob), zion::NotFoundError);
    EXPECT_EQ(auth.list_tokens(ann).size(), 1u);
    EXPECT_EQ(db->execSqlSync("SELECT COUNT(*) FROM audit_log WHERE action='token.revoked'")[0][0]
                  .as<int>(), 0);

    auth.revoke_token(id, ann);
    EXPECT_TRUE(auth.list_tokens(ann).empty());
}
