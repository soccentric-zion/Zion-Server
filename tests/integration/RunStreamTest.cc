// The live stream: what a viewer gets, from the start to the end of a run.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/RunStream.h"
#include <gtest/gtest.h>
#include <sstream>
#include <vector>

class RunStreamTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
        run = runs.start_run(R"({"modules":[{"module_id":"gpio"}]})", "long_run", "r", "");
        runs.mark_running(run.id);
    }

    void result(const std::string& test_id, int64_t seq) {
        hal::common::TestResult tr;
        tr.set_module_id("gpio");
        tr.set_test_id(test_id);
        tr.mutable_output()->set_status(hal::common::TEST_STATUS_PASS);
        runs.ingest_batch(run.id, "gpio", seq, "long_run", {tr});
    }

    bool collect(const std::string& text) {
        if (text.rfind("data: ", 0) == 0) {
            Json::Value event;
            std::string errors;
            std::istringstream in{text.substr(6)};
            EXPECT_TRUE(Json::parseFromStream(Json::CharReaderBuilder{}, in, &event, &errors));
            events.push_back(event);
        }
        return open;
    }

    std::vector<std::string> types() const {
        std::vector<std::string> out;
        for (const auto& e : events) out.push_back(e["type"].asString());
        return out;
    }

    zion::RunService runs;
    zion::Run run;
    std::vector<Json::Value> events;
    bool open = true;
};

TEST_F(RunStreamTest, ReplaysThenFollowsToTheEnd) {
    result("first", 1);
    auto stream = zion::rest::RunStream::open(
        runs, run.id, [this](const std::string& t) { return collect(t); });
    result("second", 2);
    runs.pause_run(run.id, "");
    runs.complete_run(run.id, "completed");

    ASSERT_EQ(types(), (std::vector<std::string>{"run.start", "result", "result",
                                                 "run.start", "run.complete"}));
    EXPECT_EQ(events[0]["run"]["id"].asString(), run.id);
    EXPECT_EQ(events[0]["modules"][0].asString(), "gpio");
    EXPECT_EQ(events[1]["test_id"].asString(), "first");
    EXPECT_EQ(events[2]["test_id"].asString(), "second");
    EXPECT_EQ(events[3]["run"]["status"].asString(), "paused");
    EXPECT_EQ(events[4]["run"]["status"].asString(), "completed");
    EXPECT_EQ(events[4]["total"].asInt(), 2);
    EXPECT_TRUE(stream->ping());

    events.clear();  // a finished run is replayed whole
    auto late = zion::rest::RunStream::open(
        runs, run.id, [this](const std::string& t) { return collect(t); });
    EXPECT_EQ(types(), (std::vector<std::string>{"run.start", "result", "result",
                                                 "run.complete"}));
    open = false;
    EXPECT_FALSE(late->ping());
}
