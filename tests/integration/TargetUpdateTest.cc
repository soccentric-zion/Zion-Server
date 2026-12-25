// Changing the board's details. Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/TargetsController.h"
#include <gtest/gtest.h>

class TargetUpdateTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    }

    void register_board() {
        zion::Board b;
        b.name = "kria";
        b.hostname = "kria.local";
        b.model = "KV260";
        b.hal_version = "1.0";
        b.tags_json = R"({"rack": "2"})";
        service.register_board(b, "");
    }

    static drogon::HttpRequestPtr request(const Json::Value& body, const std::string& user) {
        auto req = drogon::HttpRequest::newHttpJsonRequest(body);
        req->getAttributes()->insert("user_id", user);
        return req;
    }

    drogon::HttpStatusCode put(const Json::Value& body) {
        drogon::HttpStatusCode code{};
        api.update_board(request(body, ""),
                         [&code](const auto& r) { code = r->getStatusCode(); });
        return code;
    }

    drogon::HttpStatusCode beat(const Json::Value& body) {
        drogon::HttpStatusCode code{};
        api.heartbeat(request(body, ""),
                      [&code](const auto& r) { code = r->getStatusCode(); });
        return code;
    }

    int audited() {
        return zion::db::get_db_client()
            ->execSqlSync("SELECT COUNT(*) FROM audit_log WHERE action='board.updated'")[0][0]
            .as<int>();
    }

    zion::TargetService service;
    zion::rest::TargetsController api{service};
};

TEST_F(TargetUpdateTest, ChangesOnlyWhatIsSent) {
    register_board();
    Json::Value body;
    body["name"] = "bench";
    body["client_version"] = "2.0";
    ASSERT_EQ(put(body), drogon::k200OK);

    const auto b = *service.get_board();
    EXPECT_EQ(b.name, "bench");
    EXPECT_EQ(b.client_version, "2.0");
    EXPECT_EQ(b.hostname, "kria.local");
    EXPECT_EQ(b.model, "KV260");
    EXPECT_EQ(b.hal_version, "1.0");
    EXPECT_NE(b.tags_json.find("rack"), std::string::npos);
    EXPECT_EQ(audited(), 1);
}

TEST_F(TargetUpdateTest, NoBoardToChange) {
    Json::Value body;
    body["name"] = "bench";
    EXPECT_EQ(put(body), drogon::k404NotFound);
}

TEST_F(TargetUpdateTest, HeartbeatStoresTheVersions) {
    register_board();
    Json::Value body;
    body["hal_version"] = "1.1";
    ASSERT_EQ(beat(body), drogon::k200OK);
    ASSERT_EQ(beat(body), drogon::k200OK);

    const auto b = *service.get_board();
    EXPECT_EQ(b.hal_version, "1.1");
    EXPECT_EQ(b.name, "kria");
    EXPECT_EQ(b.hostname, "kria.local");
    EXPECT_EQ(b.status, "online");
    EXPECT_EQ(audited(), 1);  // the second one changed nothing

    Json::Value os;
    os["os_version"] = "5.2";
    ASSERT_EQ(beat(os), drogon::k200OK);
    EXPECT_EQ(service.get_board()->os_version, "5.2");
}
