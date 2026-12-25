// A saved result payload must read back byte for byte.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "repositories/ResultRepository.h"
#include "rest_api/controllers/RunsController.h"
#include "services/RunService.h"
#include <gtest/gtest.h>
#include <string>
#include <vector>

TEST(ResultPayloadTest, KeepsEveryByte) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    zion::db::get_db_client()->execSqlSync(
        "INSERT INTO runs (id) VALUES ('00000000-0000-0000-0000-000000000002')");

    zion::Result in;
    in.run_id    = "00000000-0000-0000-0000-000000000002";
    in.module_id = "cpu";
    in.mode      = "single_shot";
    in.status    = 1;
    for (int b = 0; b < 512; ++b) in.payload_bytes.push_back(static_cast<char>(b % 256));

    zion::ResultRepository repo;
    const auto saved = repo.insert(in);
    EXPECT_EQ(saved.payload_bytes, in.payload_bytes);
    const auto read = repo.find_by_id(saved.id);
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(read->payload_bytes, in.payload_bytes);

    in.payload_bytes.clear();
    EXPECT_TRUE(repo.insert(in).payload_bytes.empty());
}

TEST(ResultOrderTest, NewestFirst) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    zion::RunService runs;
    const auto id = runs.start_run("{}", "long_run", "r", "").id;
    for (int i = 1; i <= 3; ++i) {
        hal::common::TestResult tr;
        tr.set_module_id("gpio");
        tr.set_test_id("t" + std::to_string(i));
        tr.mutable_output()->set_status(hal::common::TEST_STATUS_PASS);
        tr.mutable_timestamp()->set_seconds(1000 + i);
        runs.ingest_batch(id, "gpio", i, "long_run", {tr});
    }

    auto first = [&id](const char* order) {
        auto req = drogon::HttpRequest::newHttpRequest();
        req->setParameter("limit", "1");
        if (*order) req->setParameter("order", order);
        drogon::HttpResponsePtr resp;
        zion::RunService svc;
        zion::ConfigService configs;
        zion::ModuleRegistry registry;
        zion::ModuleService modules{registry};
        zion::TargetService targets;
        zion::orchestration::BoardService board{targets, svc, registry};
        zion::rest::RunsController{svc, configs, modules, board}.results(
            req, [&resp](const drogon::HttpResponsePtr& r) { resp = r; }, id);
        return (*resp->getJsonObject())["results"][0]["test_id"].asString();
    };
    EXPECT_EQ(first(""), "t1");
    EXPECT_EQ(first("asc"), "t1");
    EXPECT_EQ(first("desc"), "t3");
}
