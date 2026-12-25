// The first admin account. Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "config/Settings.h"
#include "db/MigrationRunner.h"
#include "services/AuthService.h"
#include <gtest/gtest.h>

class AuthTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
        settings.argon2_mem_kib = 1024;  // fast enough for a test
    }

    zion::AuthSettings settings;
};

TEST_F(AuthTest, FirstAdmin) {
    zion::AuthService auth{settings};
    EXPECT_THROW(auth.create_first_admin(""), std::runtime_error);
    EXPECT_THROW(auth.create_first_admin("short"), std::runtime_error);
    EXPECT_FALSE(auth.login("admin", "short", "").has_value());

    auth.create_first_admin("first password");
    EXPECT_TRUE(auth.login("admin", "first password", "").has_value());

    // Later starts change nothing, with or without the variable.
    EXPECT_NO_THROW(auth.create_first_admin(""));
    auth.create_first_admin("another password");
    EXPECT_FALSE(auth.login("admin", "another password", "").has_value());
    EXPECT_TRUE(auth.login("admin", "first password", "").has_value());
}
