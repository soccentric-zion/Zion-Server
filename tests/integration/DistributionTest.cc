// The run ids of a distribution request. Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/ModulesController.h"
#include <gtest/gtest.h>

class DistributionTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
        run = runs.start_run(R"({"modules":[{"module_id":"gpio"}]})", "long_run", "r", "");
        runs.mark_running(run.id);
        hal::common::TestResult tr;
        tr.set_module_id("gpio");
        tr.set_test_id("t");
        tr.mutable_output()->set_status(hal::common::TEST_STATUS_PASS);
        (*tr.mutable_output()->mutable_metrics())["volts"].set_double_value(3.3);
        runs.ingest_batch(run.id, "gpio", 1, "long_run", {tr});
    }

    drogon::HttpResponsePtr get(const std::string& run_ids) {
        auto req = drogon::HttpRequest::newHttpRequest();
        req->setParameter("test_id", "t");
        req->setParameter("field", "volts");
        req->setParameter("run_ids", run_ids);
        drogon::HttpResponsePtr out;
        api.distribution(req, [&out](const drogon::HttpResponsePtr& r) { out = r; }, "gpio");
        return out;
    }

    zion::ModuleRegistry registry;
    zion::ModuleService modules{registry};
    zion::RunService runs;
    zion::CompareService compare;
    zion::rest::ModulesController api{modules, runs, compare};
    zion::Run run;
};

TEST_F(DistributionTest, ReadsTheGivenRuns) {
    const auto resp = get(run.id + ",11111111-1111-4111-8111-111111111111");
    ASSERT_EQ(resp->getStatusCode(), drogon::k200OK);
    const auto& values = (*resp->getJsonObject())["distribution"];
    ASSERT_EQ(values.size(), 1u);
    EXPECT_DOUBLE_EQ(values[0].asDouble(), 3.3);
}

TEST_F(DistributionTest, RefusesAnythingButRunIds) {
    for (const char* bad : {"x') OR 1=1 --", "00000000-0000-0000-0000-000000000000') OR ('1'='1",
                            "not-a-uuid"}) {
        const auto resp = get(run.id + "," + bad);
        EXPECT_EQ(resp->getStatusCode(), drogon::k400BadRequest) << bad;
        EXPECT_FALSE((*resp->getJsonObject())["error"].asString().empty());
    }
}
