// Runs, configs, templates and the board can be created and read back, also
// when no user is logged in and the optional fields are left out.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/ConfigsController.h"
#include "rest_api/controllers/RunsController.h"
#include "rest_api/controllers/TargetsController.h"
#include "rest_api/controllers/TemplatesController.h"
#include <gtest/gtest.h>
#include <string>

namespace {

class CreateTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    }

    static drogon::HttpRequestPtr request(const Json::Value& body) {
        return drogon::HttpRequest::newHttpJsonRequest(body);
    }

    // Returns a callback that stores the response in out.
    static auto into(drogon::HttpResponsePtr& out) {
        return [&out](const drogon::HttpResponsePtr& r) { out = r; };
    }

    static Json::Value created(const drogon::HttpResponsePtr& r) {
        EXPECT_EQ(r->getStatusCode(), drogon::k201Created);
        return *r->getJsonObject();
    }

    static Json::Value named(const std::string& name) {
        Json::Value v;
        v["name"] = name;
        return v;
    }

    drogon::HttpResponsePtr resp;
};

TEST_F(CreateTest, Run) {
    zion::RunService svc;
    zion::rest::RunsController api{svc};
    Json::Value body;
    body["config_id"] = "11111111-1111-1111-1111-111111111111";
    body["mode"] = "single_shot";
    api.create(request(body), into(resp));
    const auto run = svc.get_run(created(resp)["id"].asString());
    EXPECT_EQ(run.mode, "single_shot");
    EXPECT_NE(run.test_config_snapshot_json.find(body["config_id"].asString()),
              std::string::npos);
}

TEST_F(CreateTest, Config) {
    zion::ConfigService svc;
    zion::rest::ConfigsController api{svc};
    api.create(request(named("c")), into(resp));
    const auto cfg = svc.get(created(resp)["id"].asString());
    EXPECT_EQ(cfg.name, "c");
    EXPECT_EQ(cfg.mode, "single_shot");
}

TEST_F(CreateTest, Template) {
    zion::TemplateService svc;
    zion::rest::TemplatesController api{svc};
    api.create(request(named("t")), into(resp));
    EXPECT_EQ(svc.get(created(resp)["id"].asString()).name, "t");
}

TEST_F(CreateTest, Board) {
    zion::TargetService svc;
    zion::rest::TargetsController api{svc};
    api.register_board(request(named("b")), into(resp));
    created(resp);
    const auto board = svc.get_board();
    ASSERT_TRUE(board.has_value());
    EXPECT_EQ(board->name, "b");
    EXPECT_EQ(board->hostname, "");
}

}  // namespace
