// Removing, archiving, reading or revoking something that is not there.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/LogsController.h"
#include "rest_api/controllers/SchedulesController.h"
#include "services/AuthService.h"
#include "services/ConfigService.h"
#include "services/NotificationService.h"
#include "services/TemplateService.h"
#include "util/Errors.h"
#include <gtest/gtest.h>

class UnknownRemovalTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    }

    static std::string value(const std::string& sql) {
        return zion::db::get_db_client()->execSqlSync(sql)[0][0].as<std::string>();
    }

    template <class Call>
    static drogon::HttpStatusCode status(const Json::Value& body, Call call) {
        auto req = drogon::HttpRequest::newHttpJsonRequest(body);
        req->getAttributes()->insert(
            "user_id", value("INSERT INTO users (username, password_hash) VALUES ('u', 'x') "
                             "ON CONFLICT (username) DO UPDATE SET password_hash='x' RETURNING id"));
        drogon::HttpStatusCode code{};
        call(req, [&code](const drogon::HttpResponsePtr& r) { code = r->getStatusCode(); });
        return code;
    }

    static constexpr const char* kId = "11111111-1111-4111-8111-111111111111";
};

TEST_F(UnknownRemovalTest, NothingThereIsNotFound) {
    zion::ConfigService configs;
    zion::TemplateService templates;
    zion::ScheduleService schedules;
    zion::NotificationService notifications{zion::SmtpSettings{}};
    zion::AuthService auth{zion::AuthSettings{}};
    zion::LogService logs;

    EXPECT_THROW(configs.remove(kId, ""), zion::NotFoundError);
    EXPECT_THROW(configs.archive(kId, ""), zion::NotFoundError);
    EXPECT_THROW(templates.remove(kId, ""), zion::NotFoundError);
    EXPECT_THROW(templates.archive(kId, ""), zion::NotFoundError);
    EXPECT_THROW(schedules.remove(kId, ""), zion::NotFoundError);
    EXPECT_THROW(notifications.mark_read(kId), zion::NotFoundError);
    EXPECT_THROW(auth.revoke_token(kId, ""), zion::NotFoundError);
    EXPECT_THROW(logs.remove_bookmark(kId, ""), zion::NotFoundError);
    EXPECT_EQ(value("SELECT COUNT(*) FROM audit_log"), "0");
}

TEST_F(UnknownRemovalTest, ALineIsBookmarkedOnce) {
    const auto log_id = value("INSERT INTO log_entries (message) VALUES ('m') RETURNING id");
    zion::LogService logs;
    zion::rest::LogsController api{logs};
    Json::Value body;
    body["log_id"] = log_id;
    const auto post = [&api](const auto& req, auto&& cb) { api.create_bookmark(req, cb); };
    EXPECT_EQ(status(body, post), drogon::k201Created);
    EXPECT_EQ(status(body, post), drogon::k409Conflict);
}

TEST_F(UnknownRemovalTest, RunAtHasToBeATime) {
    zion::TemplateService templates;
    zion::Template t;
    t.name = "t";
    t.mode = "single_shot";
    t.common_config_json = "{}";
    t.modules_json = "[]";
    Json::Value body;
    body["template_id"] = templates.create(t, "").id;
    zion::ScheduleService schedules;
    zion::rest::SchedulesController api{schedules};
    const auto post = [&api](const auto& req, auto&& cb) { api.create(req, cb); };

    for (const char* bad : {"x", "2026-02-30T00:00:00Z"}) {
        body["run_at"] = bad;
        EXPECT_EQ(status(body, post), drogon::k422UnprocessableEntity) << bad;
    }
    body["run_at"] = "2030-01-01T10:00:00Z";
    EXPECT_EQ(status(body, post), drogon::k201Created);

    const auto id = value("SELECT id FROM schedules");
    body = Json::objectValue;
    body["run_at"] = "soon";
    EXPECT_EQ(status(body, [&](const auto& req, auto&& cb) { api.update(req, cb, id); }),
              drogon::k422UnprocessableEntity);
}
