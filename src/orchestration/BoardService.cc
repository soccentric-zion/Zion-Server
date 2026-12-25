#include "orchestration/BoardService.h"

#include "util/Errors.h"
#include "util/ModeName.h"
#include "util/Uuid.h"

#include <google/protobuf/io/coded_stream.h>
#include <google/protobuf/io/zero_copy_stream_impl_lite.h>
#include <spdlog/spdlog.h>

#include <set>
#include <vector>

namespace zion::orchestration {

std::string run_id_of(const std::string& wire_id) {
    const std::string run_id = wire_id.substr(0, wire_id.find('/'));
    return util::is_valid_uuid(run_id) ? run_id : "";
}

namespace {

// Every module Config with code has `repeated string test_names = 1`, so the
// message is written without the module's generated code.
std::string encode_test_names(const Json::Value& names) {
    std::string out;
    {
        google::protobuf::io::StringOutputStream stream{&out};
        google::protobuf::io::CodedOutputStream coded{&stream};
        for (const auto& name : names) {
            const std::string text = name.asString();
            coded.WriteTag(10);  // field 1, length delimited
            coded.WriteVarint32(static_cast<uint32_t>(text.size()));
            coded.WriteString(text);
        }
    }  // the streams flush into out here
    return out;
}

}  // namespace

std::string module_id_of(const std::string& wire_id) {
    const auto slash = wire_id.find('/');
    return slash == std::string::npos ? "" : wire_id.substr(slash + 1);
}

BoardService::BoardService(TargetService& targets, RunService& runs,
                           const ModuleRegistry& registry)
    : targets_(targets), runs_(runs), registry_(registry) {}

uint64_t BoardService::connect(const acadia::stream::HelloReport& hello,
                               Writer writer) {
    std::lock_guard lock{mutex_};
    auto board = targets_.get_board();
    if (!board) {
        Board fresh;
        fresh.name = hello.board_id();
        board = targets_.register_board(fresh, "");
    }
    targets_.set_online(board->id, hello.client_version(), hello.hal_version(),
                        hello.os_version(), hello.hostname(), hello.model());
    writer_  = std::move(writer);
    session_ = ++last_session_;
    spdlog::info("board: {} connected", hello.board_id());
    fail_lost_runs(hello);
    reconcile(hello);
    return session_;
}

void BoardService::disconnect(uint64_t session) {
    std::lock_guard lock{mutex_};
    if (session == 0 || session != session_) return;  // already replaced
    writer_  = nullptr;
    session_ = 0;
    if (auto board = targets_.get_board()) targets_.heartbeat(board->id, "offline");
    spdlog::info("board: disconnected");
}

void BoardService::heartbeat(uint64_t session) {
    std::lock_guard lock{mutex_};
    if (session == 0 || session != session_) return;
    if (auto board = targets_.get_board()) targets_.heartbeat(board->id, "online");
}

Run BoardService::start_run(const Json::Value& spec, const std::string& name,
                            const std::string& user_id) {
    std::lock_guard lock{mutex_};
    if (!writer_) throw ConflictError("no board is connected");

    const Run run = runs_.start_run(Json::FastWriter{}.write(spec),
                                    spec["mode"].asString(), name, user_id);
    // Before sending: results can arrive at once.
    runs_.mark_running(run.id);
    for (const auto& module : spec["modules"]) {
        runs_.add_module(run.id, module["module_id"].asString());
    }
    for (const auto& module : spec["modules"]) {
        if (!send_module(run.id, spec, module)) {
            runs_.complete_run(run.id, "failed", "the board disconnected");
            break;
        }
    }
    return runs_.get_run(run.id);
}

bool BoardService::send_module(const std::string& run_id, const Json::Value& spec,
                               const Json::Value& module) {
    const std::string module_id = module["module_id"].asString();
    const std::string wire_id = wire_run_id(run_id, module_id);

    acadia::stream::ServerMessage message;
    auto* configure = message.mutable_configure_run();
    configure->set_run_id(wire_id);
    configure->set_module_id(module_id);
    configure->set_mode(static_cast<hal::common::ExecutionMode>(
        util::mode_number(spec["mode"].asString())));

    auto* common = configure->mutable_common();
    common->set_interval_ms(spec["interval_ms"].asInt());
    common->set_duration_ms(spec["duration_ms"].asInt64());
    common->set_run_forever(spec["run_forever"].asBool());
    common->set_poll_interval_ms(spec["poll_interval_ms"].asInt());

    const auto info = registry_.find(module_id);
    auto* any = configure->mutable_module_config();
    any->set_type_url(info ? info->config_type_url : "");
    any->set_value(encode_test_names(module["test_names"]));

    for (const auto& item : module["monitor_item_names"]) {
        configure->mutable_monitoring()->add_monitor_item_names(item.asString());
    }
    if (const Json::Value& c = module["condition"]; c.isObject()) {
        auto* condition = configure->mutable_condition();
        condition->set_test_name(c["test_name"].asString());
        condition->set_expected_pass(c["expected_pass"].asBool());
        condition->set_expression(c["expression"].asString());
    }
    if (!writer_(message)) return false;

    acadia::stream::ServerMessage start;
    start.mutable_start_run()->set_run_id(wire_id);
    return writer_(start);
}

bool BoardService::send_command(const std::string& wire_id, Command command) {
    if (!writer_) return false;
    acadia::stream::ServerMessage message;
    switch (command) {
    case Command::kStop: message.mutable_stop_run()->set_run_id(wire_id); break;
    case Command::kPause: message.mutable_pause_run()->set_run_id(wire_id); break;
    case Command::kResume: message.mutable_resume_run()->set_run_id(wire_id); break;
    }
    return writer_(message);
}

void BoardService::command_run(const std::string& run_id, Command command) {
    for (const auto& module_id : runs_.unfinished_modules(run_id)) {
        send_command(wire_run_id(run_id, module_id), command);
    }
}

void BoardService::fail_lost_runs(const acadia::stream::HelloReport& hello) {
    // The board lists a run until all its results are acknowledged, so one that
    // is missing and unfinished here will never finish.
    std::set<std::string> known;
    for (const auto& active : hello.runs()) {
        if (active.state() != acadia::stream::FAILED) known.insert(active.run_id());
    }
    for (const char* status : {"running", "paused"}) {
        RunFilter filter;
        filter.status = status;
        filter.limit  = 1000;
        for (const auto& run : runs_.list_runs(filter)) {
            for (const auto& module_id : runs_.unfinished_modules(run.id)) {
                if (known.count(wire_run_id(run.id, module_id))) continue;
                runs_.complete_run(run.id, "failed",
                                   "the board restarted before " + module_id + " finished");
                break;
            }
        }
    }
}

void BoardService::reconcile(const acadia::stream::HelloReport& hello) {
    for (const auto& active : hello.runs()) {
        const std::string run_id = run_id_of(active.run_id());
        if (run_id.empty()) continue;
        if (active.state() != acadia::stream::RUNNING &&
            active.state() != acadia::stream::PAUSED) {
            continue;
        }
        std::string status;  // empty: the run was deleted
        try {
            status = runs_.get_run(run_id).status;
        } catch (const NotFoundError&) {
        }
        // Cancelled, refused, deleted, paused or resumed while the board was away.
        if (status.empty() || status == "cancelled" || status == "failed") {
            send_command(active.run_id(), Command::kStop);
        } else if (status == "paused" && active.state() == acadia::stream::RUNNING) {
            send_command(active.run_id(), Command::kPause);
        } else if (status == "running" && active.state() == acadia::stream::PAUSED) {
            send_command(active.run_id(), Command::kResume);
        }
    }
}

void BoardService::cancel_run(const std::string& run_id, const std::string& user_id) {
    std::lock_guard lock{mutex_};
    if (!util::is_valid_uuid(run_id)) throw NotFoundError("run " + run_id);
    const std::string status = runs_.get_run(run_id).status;
    if (status != "queued" && status != "running" && status != "paused") {
        throw ConflictError("the run is already " + status);
    }
    runs_.cancel_run(run_id, user_id);
    command_run(run_id, Command::kStop);
}

Run BoardService::run_for_command(const std::string& run_id, const std::string& wanted) {
    if (!util::is_valid_uuid(run_id)) throw NotFoundError("run " + run_id);
    Run run = runs_.get_run(run_id);
    if (run.status != wanted) throw ConflictError("the run is " + run.status);
    if (run.mode == "single_shot") {
        throw ConflictError("a single shot run cannot be paused");
    }
    if (!writer_) throw ConflictError("no board is connected");
    return run;
}

void BoardService::pause_run(const std::string& run_id, const std::string& user_id) {
    std::lock_guard lock{mutex_};
    run_for_command(run_id, "running");
    runs_.pause_run(run_id, user_id);
    command_run(run_id, Command::kPause);
}

void BoardService::resume_run(const std::string& run_id, const std::string& user_id) {
    std::lock_guard lock{mutex_};
    run_for_command(run_id, "paused");
    runs_.resume_run(run_id, user_id);
    command_run(run_id, Command::kResume);
}

bool BoardService::on_result_batch(const acadia::stream::TestResultBatch& batch) {
    std::lock_guard lock{mutex_};
    const std::string run_id = run_id_of(batch.run_id());
    try {
        if (run_id.empty()) throw NotFoundError("run " + batch.run_id());
        runs_.get_run(run_id);

        const std::string module_id = module_id_of(batch.run_id());
        std::vector<hal::common::TestResult> results;
        for (const auto& sample : batch.samples()) {
            hal::common::TestResult result;
            if (!sample.payload().UnpackTo(&result) ||
                result.output().status() == hal::common::TEST_STATUS_UNSPECIFIED) {
                spdlog::warn("board: unreadable result dropped run_id={}", run_id);
                continue;
            }
            if (result.module_id().empty()) result.set_module_id(batch.module_id());
            results.push_back(std::move(result));
        }
        // A batch sent again is stored once, and still finishes its module.
        runs_.ingest_batch(run_id, module_id, batch.batch_seq(),
                           util::mode_name(batch.mode()), results);

        if (batch.terminal()) runs_.finish_module(run_id, module_id_of(batch.run_id()));
    } catch (const NotFoundError&) {
        // The run was deleted: acknowledge, or the board sends it for ever.
        spdlog::warn("board: results for unknown run_id={} dropped", batch.run_id());
    } catch (const std::exception& e) {
        spdlog::error("board: storing results failed run_id={}: {}", run_id, e.what());
        return false;
    }
    return true;
}


void BoardService::on_configure_ack(const acadia::stream::ConfigureAck& ack) {
    if (ack.ok()) return;
    std::lock_guard lock{mutex_};
    const std::string run_id = run_id_of(ack.run_id());
    std::string reason = module_id_of(ack.run_id()) + ": the board refused it: " + ack.error();
    if (!ack.field().empty()) reason += " (field " + ack.field() + ")";
    spdlog::warn("board: run_id={} {}", run_id, reason);
    try {
        if (run_id.empty()) throw NotFoundError("run " + ack.run_id());
        runs_.get_run(run_id);
        runs_.complete_run(run_id, "failed", reason);
        command_run(run_id, Command::kStop);
    } catch (const std::exception& e) {
        spdlog::warn("board: refusal not recorded: {}", e.what());
    }
}

}  // namespace zion::orchestration
