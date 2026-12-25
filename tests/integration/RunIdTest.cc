// A path naming no run answers 404. Requires a real PostgreSQL instance.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/RunId.h"
#include <gtest/gtest.h>

TEST(RunIdTest, UnknownAndBadIdsAreNotFound) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    zion::RunService runs;
    const auto id = runs.start_run("{}", "single_shot", "r", "").id;

    auto status = [&runs](const std::string& path) {
        auto req = drogon::HttpRequest::newHttpRequest();
        req->setPath(path);
        const auto resp = zion::rest::check_run_id(req, runs);
        return resp ? static_cast<int>(resp->getStatusCode()) : 200;
    };
    EXPECT_EQ(status("/api/v1/runs"), 200);
    EXPECT_EQ(status("/api/v1/runs/" + id), 200);
    EXPECT_EQ(status("/api/v1/runs/" + id + "/results"), 200);
    EXPECT_EQ(status("/api/v1/runs/" + id + "/compare/" + id), 200);
    for (const std::string bad : {"not-a-uuid", "11111111-1111-4111-8111-111111111111"}) {
        EXPECT_EQ(status("/api/v1/runs/" + bad), 404) << bad;
        EXPECT_EQ(status("/api/v1/runs/" + bad + "/results"), 404) << bad;
        EXPECT_EQ(status("/API/v1/Runs/" + bad + "/logs"), 404) << bad;
        EXPECT_EQ(status("/api/v1/runs/" + id + "/compare/" + bad), 404) << bad;
    }
}
