// Only its owner removes a bookmark; a login needs a JSON object.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/AuthController.h"
#include "rest_api/controllers/LogsController.h"
#include "util/Errors.h"
#include <gtest/gtest.h>

TEST(BookmarkOwnerTest, AnotherUsersBookmarkIsNotFound) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    auto db = zion::db::get_db_client();
    const auto one = [&db](const std::string& sql) {
        return db->execSqlSync(sql)[0][0].as<std::string>();
    };
    const auto ann = one("INSERT INTO users (username, password_hash) VALUES ('ann','x') RETURNING id");
    const auto bob = one("INSERT INTO users (username, password_hash) VALUES ('bob','x') RETURNING id");
    const auto line = one("INSERT INTO log_entries (message) VALUES ('m') RETURNING id");

    zion::LogService logs;
    zion::rest::LogsController api{logs};
    const auto id = logs.create_bookmark(ann, line, "").id;
    const auto remove = [&](const std::string& user) {
        auto req = drogon::HttpRequest::newHttpRequest();
        req->getAttributes()->insert("user_id", user);
        drogon::HttpStatusCode code{};
        api.delete_bookmark(req, [&code](const auto& r) { code = r->getStatusCode(); }, id);
        return code;
    };

    EXPECT_THROW(remove(bob), zion::NotFoundError);  // answers 404
    EXPECT_EQ(logs.list_bookmarks(ann).size(), 1u);
    EXPECT_EQ(remove(ann), drogon::k200OK);
    EXPECT_TRUE(logs.list_bookmarks(ann).empty());
}

TEST(LoginBodyTest, AnythingButAJsonObjectIsABadRequest) {
    zion::AuthService auth{zion::AuthSettings{}};
    zion::rest::AuthController api{auth};
    for (const char* body : {"x", "", "[1]", "5", R"({"username": {}, "password": "p"})"}) {
        auto req = drogon::HttpRequest::newHttpRequest();
        req->setContentTypeCode(drogon::CT_APPLICATION_JSON);
        req->setBody(body);
        drogon::HttpResponsePtr resp;
        api.login(req, [&resp](const auto& r) { resp = r; });
        ASSERT_TRUE(resp) << body;
        EXPECT_EQ(resp->getStatusCode(), drogon::k400BadRequest) << body;
    }
}
