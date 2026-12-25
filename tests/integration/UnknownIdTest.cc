// Ids that name nothing. Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/LogsController.h"
#include "services/ConfigService.h"
#include "util/Errors.h"
#include <gtest/gtest.h>

class UnknownIdTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    }

    static constexpr const char* kId = "11111111-1111-4111-8111-111111111111";
};

TEST_F(UnknownIdTest, BookmarkNeedsALogLine) {
    zion::LogService logs;
    zion::rest::LogsController api{logs};
    const auto post = [&api](const std::string& log_id) {
        Json::Value body;
        body["log_id"] = log_id;
        auto req = drogon::HttpRequest::newHttpJsonRequest(body);
        req->getAttributes()->insert("user_id", std::string{kId});
        drogon::HttpStatusCode code{};
        api.create_bookmark(req, [&code](const auto& r) { code = r->getStatusCode(); });
        return code;
    };
    EXPECT_EQ(post("x"), drogon::k400BadRequest);
    EXPECT_EQ(post(kId), drogon::k404NotFound);
}

TEST_F(UnknownIdTest, UpdatingAnUnknownConfigLeavesNoTrace) {
    zion::ConfigService configs;
    zion::TestConfig c;
    c.id = kId;
    c.common_config_json = "{}";
    c.modules_json = "[]";
    EXPECT_THROW(configs.update(c, ""), zion::NotFoundError);
    EXPECT_EQ(zion::db::get_db_client()
                  ->execSqlSync("SELECT COUNT(*) FROM audit_log")[0][0].as<int>(), 0);
}
