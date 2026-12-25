// The first admin account. Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "config/Settings.h"
#include "db/MigrationRunner.h"
#include "rest_api/Auth.h"
#include "services/AuthService.h"
#include "util/Errors.h"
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

namespace {
drogon::HttpRequestPtr get(const std::string& path, const std::string& token = "") {
    auto req = drogon::HttpRequest::newHttpRequest();
    req->setMethod(drogon::Get);
    req->setPath(path);
    if (!token.empty()) req->addHeader("authorization", "Bearer " + token);
    return req;
}
}  // namespace

TEST_F(AuthTest, EveryPathNeedsALoginExceptThePublicOnes) {
    zion::AuthService auth{settings};
    auth.create_first_admin("first password");
    const auto login = auth.login("admin", "first password", "");
    ASSERT_TRUE(login.has_value());
    using zion::rest::check_login;

    for (const char* path : {"/api/v1/health", "/api/v1/openapi.json", "/api/v1/auth/login"}) {
        EXPECT_EQ(check_login(get(path), auth), nullptr) << path;
    }
    for (const char* path : {"/api/v1/runs", "/api/v1/target", "/API/V1/RUNS", "/api/v1/backup"}) {
        const auto refused = check_login(get(path), auth);
        ASSERT_NE(refused, nullptr) << path;
        EXPECT_EQ(refused->getStatusCode(), drogon::k401Unauthorized);
        EXPECT_NE(check_login(get(path, "wrong"), auth), nullptr);
    }

    auto req = get("/api/v1/runs", login->token);
    EXPECT_EQ(check_login(req, auth), nullptr);
    EXPECT_EQ(req->getAttributes()->get<std::string>("user_id"), login->user.id);

    // EventSource cannot set headers.
    auto stream = get("/api/v1/runs/1/stream");
    stream->setParameter("access_token", login->token);
    EXPECT_EQ(check_login(stream, auth), nullptr);
    auto list = get("/api/v1/runs");
    list->setParameter("access_token", login->token);
    EXPECT_NE(check_login(list, auth), nullptr);
}

TEST_F(AuthTest, LoginsEnd) {
    zion::AuthService auth{settings};
    auth.create_first_admin("first password");
    const auto one = auth.login("admin", "first password", "")->token;
    const auto two = auth.login("admin", "first password", "")->token;
    const auto kept = auth.create_api_token(*auth.authenticate_token(one), "script").second;

    auth.logout(one);
    EXPECT_FALSE(auth.authenticate_token(one).has_value());

    const auto three = auth.login("admin", "first password", "")->token;
    const auto user = *auth.authenticate_token(two);
    EXPECT_THROW(auth.change_password(user, "wrong", "second password", two), zion::AuthError);
    auth.change_password(user, "first password", "second password", two);
    EXPECT_TRUE(auth.authenticate_token(two).has_value());
    EXPECT_FALSE(auth.authenticate_token(three).has_value());
    EXPECT_TRUE(auth.authenticate_token(kept).has_value());

    // A login runs out.
    zion::db::get_db_client()->execSqlSync(
        "UPDATE api_tokens SET expires_at = NOW() - INTERVAL '1 second' WHERE expires_at IS NOT NULL");
    EXPECT_FALSE(auth.authenticate_token(two).has_value());
}
