// The board is online only while its Client stream is open.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "orchestration/BoardService.h"
#include "util/Errors.h"
#include <vector>
#include <gtest/gtest.h>

class BoardServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
        hello.set_board_id("board-1");
        hello.set_client_version("1.0");
        hello.set_hal_version("2.0");
        hello.set_os_version("3.0");
    }

    static bool write(const acadia::stream::ServerMessage&) { return true; }

    zion::TargetService targets;
    zion::RunService runs;
    zion::ModuleRegistry registry;
    acadia::stream::HelloReport hello;
};

TEST_F(BoardServiceTest, OnlineWhileConnected) {
    zion::orchestration::BoardService board{targets, runs, registry};
    const auto first = board.connect(hello, write);
    auto row = targets.get_board();
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(row->name, "board-1");
    EXPECT_EQ(row->status, "online");
    EXPECT_EQ(row->client_version, "1.0");
    EXPECT_EQ(row->hal_version, "2.0");
    EXPECT_EQ(row->os_version, "3.0");

    // A reconnect replaces the stream; the old one ending changes nothing.
    const auto second = board.connect(hello, write);
    board.disconnect(first);
    EXPECT_EQ(targets.get_board()->status, "online");

    board.disconnect(second);
    EXPECT_EQ(targets.get_board()->status, "offline");
}

namespace {

Json::Value spec_for(std::initializer_list<const char*> modules,
                     const char* mode = "single_shot") {
    Json::Value spec;
    spec["mode"] = mode;
    for (const char* id : modules) {
        Json::Value module;
        module["module_id"] = id;
        module["test_names"] = Json::arrayValue;
        module["test_names"].append(std::string{id} + "_test");
        spec["modules"].append(module);
    }
    return spec;
}

acadia::stream::TestResultBatch batch_for(const std::string& wire_id, int seq, bool terminal,
                                          hal::common::TestStatus status) {
    acadia::stream::TestResultBatch batch;
    batch.set_run_id(wire_id);
    batch.set_batch_seq(seq);
    batch.set_module_id(wire_id.substr(wire_id.find('/') + 1));
    batch.set_mode(hal::common::SINGLE_SHOT);
    batch.set_terminal(terminal);
    hal::common::TestResult result;
    result.set_module_id(batch.module_id());
    result.set_test_id("t");
    result.mutable_output()->set_status(status);
    batch.add_samples()->mutable_payload()->PackFrom(result);
    return batch;
}

}  // namespace

// Records what the server sends to the board.
class BoardRunTest : public BoardServiceTest {
protected:
    std::string connect() {
        board.connect(hello, [this](const acadia::stream::ServerMessage& m) {
            sent.push_back(m);
            return true;
        });
        return {};
    }

    std::vector<zion::Result> results(const std::string& run_id) {
        zion::ResultFilter f;
        f.run_id = run_id;
        return runs.get_results(f);
    }

    zion::orchestration::BoardService board{targets, runs, registry};
    std::vector<acadia::stream::ServerMessage> sent;
};

TEST_F(BoardRunTest, SendsEveryModuleAndStoresWhatComesBack) {
    EXPECT_THROW(board.start_run(spec_for({"gpio"}), "r", ""), zion::ConflictError);
    EXPECT_TRUE(runs.list_runs({}).empty());

    connect();
    const auto run = board.start_run(spec_for({"gpio", "cpu"}), "r", "");
    EXPECT_EQ(run.status, "running");
    ASSERT_EQ(sent.size(), 4u);
    EXPECT_EQ(sent[0].configure_run().run_id(), run.id + "/gpio");
    EXPECT_EQ(sent[0].configure_run().module_id(), "gpio");
    EXPECT_EQ(sent[0].configure_run().mode(), hal::common::SINGLE_SHOT);
    EXPECT_FALSE(sent[0].configure_run().module_config().value().empty());
    EXPECT_EQ(sent[1].start_run().run_id(), run.id + "/gpio");
    EXPECT_EQ(sent[3].start_run().run_id(), run.id + "/cpu");

    const auto batch = batch_for(run.id + "/gpio", 1, false, hal::common::TEST_STATUS_PASS);
    EXPECT_TRUE(board.on_result_batch(batch));
    const auto saved = results(run.id);
    ASSERT_EQ(saved.size(), 1u);
    EXPECT_EQ(saved[0].module_id, "gpio");
    EXPECT_EQ(saved[0].mode, "single_shot");
    EXPECT_EQ(saved[0].payload_type_url, "type.googleapis.com/hal.common.TestResult");
    hal::common::TestResult kept;
    ASSERT_TRUE(kept.ParseFromArray(saved[0].payload_bytes.data(),
                                    static_cast<int>(saved[0].payload_bytes.size())));
    EXPECT_EQ(kept.test_id(), "t");

    // A batch of a deleted run is acknowledged and dropped.
    EXPECT_TRUE(board.on_result_batch(batch_for("_system/gpio", 1, true,
                                                hal::common::TEST_STATUS_PASS)));
}

TEST_F(BoardRunTest, EndsWhenEveryModuleIsDone) {
    connect();
    const auto pass = hal::common::TEST_STATUS_PASS;

    const auto run = board.start_run(spec_for({"gpio", "cpu"}), "r", "");
    board.on_result_batch(batch_for(run.id + "/gpio", 1, true, pass));
    EXPECT_EQ(runs.get_run(run.id).status, "running");
    board.on_result_batch(batch_for(run.id + "/cpu", 1, true, pass));
    EXPECT_EQ(runs.get_run(run.id).status, "completed");

    for (const auto bad : {hal::common::TEST_STATUS_FAIL, hal::common::TEST_STATUS_ERROR,
                           hal::common::TEST_STATUS_TIMEOUT}) {
        const auto failing = board.start_run(spec_for({"gpio", "cpu"}), "r", "");
        board.on_result_batch(batch_for(failing.id + "/gpio", 1, true, bad));
        EXPECT_EQ(runs.get_run(failing.id).status, "running");
        board.on_result_batch(batch_for(failing.id + "/cpu", 1, true, pass));
        EXPECT_EQ(runs.get_run(failing.id).status, "failed") << bad;
        EXPECT_FALSE(runs.get_run(failing.id).ended_at.empty());
    }
}

TEST_F(BoardRunTest, RefusalFailsTheRunWithTheReason) {
    connect();
    const auto run = board.start_run(spec_for({"gpio", "cpu"}), "r", "");
    acadia::stream::ConfigureAck ack;
    ack.set_run_id(run.id + "/cpu");
    ack.set_ok(true);
    board.on_configure_ack(ack);
    EXPECT_EQ(runs.get_run(run.id).status, "running");

    ack.set_ok(false);
    ack.set_error("unknown module \"cpu\"");
    board.on_configure_ack(ack);
    EXPECT_EQ(runs.get_run(run.id).status, "failed");
    EXPECT_EQ(runs.get_run(run.id).error_message,
              "cpu: the board refused it: unknown module \"cpu\"");
}

TEST_F(BoardRunTest, CancelStopsTheBoardAndStaysCancelled) {
    connect();
    const auto run = board.start_run(spec_for({"gpio", "cpu"}), "r", "");
    const auto pass = hal::common::TEST_STATUS_PASS;
    board.on_result_batch(batch_for(run.id + "/gpio", 1, true, pass));
    sent.clear();

    board.cancel_run(run.id, "");
    ASSERT_EQ(sent.size(), 1u);  // gpio had finished already
    EXPECT_EQ(sent[0].stop_run().run_id(), run.id + "/cpu");
    EXPECT_EQ(runs.get_run(run.id).status, "cancelled");
    EXPECT_FALSE(runs.get_run(run.id).ended_at.empty());

    board.on_result_batch(batch_for(run.id + "/cpu", 1, true, hal::common::TEST_STATUS_ABORTED));
    EXPECT_EQ(runs.get_run(run.id).status, "cancelled");
    EXPECT_EQ(results(run.id).size(), 2u);
    EXPECT_THROW(board.cancel_run(run.id, ""), zion::ConflictError);
}

TEST_F(BoardRunTest, StopsOnReconnectWhatWasCancelledMeanwhile) {
    connect();
    const auto run = board.start_run(spec_for({"gpio"}), "r", "");
    auto* active = hello.add_runs();
    active->set_run_id(run.id + "/gpio");
    active->set_state(acadia::stream::RUNNING);

    sent.clear();
    connect();
    EXPECT_TRUE(sent.empty());  // still wanted

    runs.cancel_run(run.id, "");  // the stop never reached the board
    connect();
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(sent[0].stop_run().run_id(), run.id + "/gpio");
}

TEST_F(BoardRunTest, PauseAndResumeReachTheBoard) {
    connect();
    const auto once = board.start_run(spec_for({"gpio"}), "r", "");
    EXPECT_THROW(board.pause_run(once.id, ""), zion::ConflictError);

    const auto run = board.start_run(spec_for({"gpio"}, "long_run"), "r", "");
    EXPECT_THROW(board.resume_run(run.id, ""), zion::ConflictError);
    sent.clear();
    board.pause_run(run.id, "");
    EXPECT_EQ(runs.get_run(run.id).status, "paused");
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(sent[0].pause_run().run_id(), run.id + "/gpio");

    // The board did not get it and reconnects still running.
    auto* active = hello.add_runs();
    active->set_run_id(run.id + "/gpio");
    active->set_state(acadia::stream::RUNNING);
    sent.clear();
    connect();
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(sent[0].pause_run().run_id(), run.id + "/gpio");

    sent.clear();
    board.resume_run(run.id, "");
    EXPECT_EQ(runs.get_run(run.id).status, "running");
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(sent[0].resume_run().run_id(), run.id + "/gpio");
}

TEST_F(BoardRunTest, ABatchIsStoredOnceAndWhole) {
    connect();
    const auto run = board.start_run(spec_for({"gpio"}), "r", "");
    auto batch = batch_for(run.id + "/gpio", 1, true, hal::common::TEST_STATUS_PASS);
    hal::common::TestResult second;
    second.set_module_id("gpio");
    second.set_test_id("boom");
    second.mutable_output()->set_status(hal::common::TEST_STATUS_PASS);
    batch.add_samples()->mutable_payload()->PackFrom(second);

    // The second result cannot be saved: nothing is, and there is no ack.
    auto db = zion::db::get_db_client();
    db->execSqlSync("ALTER TABLE results ADD CONSTRAINT no_boom CHECK (test_id <> 'boom')");
    EXPECT_FALSE(board.on_result_batch(batch));
    EXPECT_TRUE(results(run.id).empty());
    EXPECT_EQ(runs.get_run(run.id).status, "running");

    db->execSqlSync("ALTER TABLE results DROP CONSTRAINT no_boom");
    EXPECT_TRUE(board.on_result_batch(batch));
    EXPECT_TRUE(board.on_result_batch(batch));  // sent again after a reconnect
    EXPECT_EQ(results(run.id).size(), 2u);
    EXPECT_EQ(runs.get_run(run.id).status, "completed");
}

TEST_F(BoardRunTest, RunsTheBoardForgotFail) {
    connect();
    const auto lost = board.start_run(spec_for({"gpio"}), "r", "");
    const auto kept = board.start_run(spec_for({"cpu"}, "long_run"), "r", "");
    const auto broken = board.start_run(spec_for({"gpio", "cpu"}), "r", "");
    const auto done = board.start_run(spec_for({"gpio"}), "r", "");
    board.on_result_batch(batch_for(done.id + "/gpio", 1, true, hal::common::TEST_STATUS_PASS));

    auto report = [&](const std::string& wire_id, acadia::stream::RunState state) {
        auto* active = hello.add_runs();
        active->set_run_id(wire_id);
        active->set_state(state);
    };
    report(kept.id + "/cpu", acadia::stream::RUNNING);
    report(broken.id + "/gpio", acadia::stream::FAILED);
    report(broken.id + "/cpu", acadia::stream::RUNNING);
    sent.clear();
    connect();

    EXPECT_EQ(runs.get_run(lost.id).status, "failed");
    EXPECT_EQ(runs.get_run(lost.id).error_message, "the board restarted before gpio finished");
    EXPECT_EQ(runs.get_run(kept.id).status, "running");
    EXPECT_EQ(runs.get_run(broken.id).status, "failed");
    EXPECT_EQ(runs.get_run(done.id).status, "completed");
    ASSERT_EQ(sent.size(), 1u);  // the part of a failed run still going
    EXPECT_EQ(sent[0].stop_run().run_id(), broken.id + "/cpu");
}

TEST_F(BoardRunTest, RunsSurviveAServerRestart) {
    connect();
    const auto going = board.start_run(spec_for({"gpio"}, "long_run"), "r", "");
    const auto paused = board.start_run(spec_for({"cpu"}, "long_run"), "r", "");
    board.pause_run(paused.id, "");
    const auto unsent = runs.start_run("{}", "single_shot", "r", "");

    EXPECT_EQ(runs.reconcile_stale_runs(), 1);
    EXPECT_EQ(runs.get_run(going.id).status, "running");
    EXPECT_EQ(runs.get_run(paused.id).status, "paused");
    EXPECT_EQ(runs.get_run(unsent.id).status, "failed");
}
