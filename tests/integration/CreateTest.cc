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
        ::setenv("ZION_SESSION_SECRET", "0123456789012345678901234567890123", 1);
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

// A run keeps its own copy of what it executes.
TEST_F(CreateTest, Run) {
    zion::ModuleRegistry registry;
    registry.load(zion::load_settings().registry_path);
    zion::ModuleService modules{registry};
    zion::ConfigService configs;
    zion::RunService svc;
    zion::TargetService targets;
    zion::orchestration::BoardService board{targets, svc, registry};
    zion::rest::RunsController api{svc, configs, modules, board};

    board.connect({}, [](const acadia::stream::ServerMessage&) { return true; });

    // As the Dashboard saves it.
    zion::TestConfig config;
    config.name = "gpio check";
    config.mode = "long_run";
    config.common_config_json = R"({"interval_ms":500,"duration_ms":2000})";
    config.modules_json =
        R"([{"module_id":"gpio","config":{"test_names":["testGpioout1"]}},
            {"module_id":"cpu","enabled":false}])";
    config = configs.create(config, "");

    Json::Value body;
    body["config_id"] = config.id;
    api.create(request(body), into(resp));
    const auto run = svc.get_run(created(resp)["id"].asString());
    EXPECT_EQ(run.name, "gpio check");
    EXPECT_EQ(run.mode, "long_run");

    const auto spec = (*resp->getJsonObject())["selection"];
    EXPECT_EQ(spec["interval_ms"].asInt(), 500);
    EXPECT_EQ(spec["duration_ms"].asInt(), 2000);
    ASSERT_EQ(spec["modules"].size(), 1u);
    EXPECT_EQ(spec["modules"][0]["module_id"].asString(), "gpio");
    ASSERT_EQ(spec["modules"][0]["test_names"].size(), 1u);
    EXPECT_EQ(spec["modules"][0]["test_names"][0].asString(), "testGpioout1");

    // Changing the config afterwards does not change the run.
    config.modules_json = R"([{"module_id":"cpu"}])";
    configs.update(config, "");
    EXPECT_EQ(svc.get_run(run.id).test_config_snapshot_json, run.test_config_snapshot_json);
}

TEST_F(CreateTest, RunIsRejected) {
    zion::ModuleRegistry registry;
    registry.load(zion::load_settings().registry_path);
    zion::ModuleService modules{registry};
    zion::ConfigService configs;
    zion::RunService svc;
    zion::TargetService targets;
    zion::orchestration::BoardService board{targets, svc, registry};
    zion::rest::RunsController api{svc, configs, modules, board};

    auto status_for = [&](const std::string& config_id) {
        Json::Value body;
        body["config_id"] = config_id;
        api.create(request(body), into(resp));
        return resp->getStatusCode();
    };
    auto saved = [&](const std::string& modules_json) {
        zion::TestConfig c;
        c.name = "c";
        c.modules_json = modules_json;
        return configs.create(c, "").id;
    };

    EXPECT_EQ(status_for(""), drogon::k422UnprocessableEntity);
    EXPECT_EQ(status_for("11111111-1111-4111-8111-111111111111"), drogon::k404NotFound);
    EXPECT_EQ(status_for(saved("[]")), drogon::k422UnprocessableEntity);
    EXPECT_EQ(status_for(saved(R"([{"module_id":"warp_drive"}])")),
              drogon::k422UnprocessableEntity);
    EXPECT_TRUE(svc.list_runs({}).empty());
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

TEST_F(CreateTest, SecondBoardIsRefused) {
    zion::TargetService svc;
    zion::rest::TargetsController api{svc};
    Json::Value body;
    body["name"] = "one";
    api.register_board(request(body), into(resp));
    ASSERT_EQ(resp->getStatusCode(), drogon::k201Created);
    api.register_board(request(body), into(resp));
    EXPECT_EQ(resp->getStatusCode(), drogon::k409Conflict);
}
