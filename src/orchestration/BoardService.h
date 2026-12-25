#pragma once
// orchestration/BoardService.h — the one board and its open Client stream.

#include "registry/ModuleRegistry.h"
#include "services/RunService.h"
#include "services/TargetService.h"

#include "client_service.pb.h"

#include <json/json.h>

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

namespace zion::orchestration {

// The Client runs one module per run_id, so each module of a run is sent to the
// board under its own id, "<run id>/<module id>".
inline std::string wire_run_id(const std::string& run_id, const std::string& module_id) {
    return run_id + "/" + module_id;
}

// The run a run_id from the board belongs to; empty if it names none
// (the Client uses "_system" for logs outside a run).
std::string run_id_of(const std::string& wire_id);

// The module a run_id from the board belongs to; empty if it names none.
std::string module_id_of(const std::string& wire_id);

class BoardService {
public:
    // Writes one message to the board's stream; false once the stream is gone.
    using Writer = std::function<bool(const acadia::stream::ServerMessage&)>;

    BoardService(TargetService& targets, RunService& runs,
                 const ModuleRegistry& registry);

    // The board said hello on a new stream. The newest stream wins.
    // Returns the id to pass to disconnect() and heartbeat().
    uint64_t connect(const acadia::stream::HelloReport& hello, Writer writer);

    // The stream ended. The writer is not used after this returns.
    void disconnect(uint64_t session);

    void heartbeat(uint64_t session);

    const ModuleRegistry& registry() const { return registry_; }

    // Saves a run of spec (see RunSpec.h) and sends it to the board.
    // Throws ConflictError if no board is connected.
    Run start_run(const Json::Value& spec, const std::string& name,
                  const std::string& user_id);

    // Ends the run as cancelled and tells the board to stop it.
    // Throws NotFoundError, or ConflictError if the run is already over.
    void cancel_run(const std::string& run_id, const std::string& user_id);

    // Holds or continues a repeating run on the board. Throws NotFoundError, or
    // ConflictError if the run is in another state, is single shot (the board
    // cannot hold it) or no board is connected.
    void pause_run(const std::string& run_id, const std::string& user_id);
    void resume_run(const std::string& run_id, const std::string& user_id);

    // Stores the results of one batch. True if the batch may be acknowledged.
    bool on_result_batch(const acadia::stream::TestResultBatch& batch);

    // A refused module fails its run, with the board's reason.
    void on_configure_ack(const acadia::stream::ConfigureAck& ack);

private:
    enum class Command { kStop, kPause, kResume };
    // The run, if it is in the wanted state and the board can be told.
    Run run_for_command(const std::string& run_id, const std::string& wanted);
    bool send_command(const std::string& wire_id, Command command);
    // To every module of the run that has not finished.
    void command_run(const std::string& run_id, Command command);
    // Fails the runs the board no longer knows: it restarted during them.
    void fail_lost_runs(const acadia::stream::HelloReport& hello);
    // Corrects what the board still runs according to its hello.
    void reconcile(const acadia::stream::HelloReport& hello);

    bool send_module(const std::string& run_id, const Json::Value& spec,
                     const Json::Value& module);

    TargetService&        targets_;
    RunService&           runs_;
    const ModuleRegistry& registry_;
    std::mutex     mutex_;
    Writer         writer_;          // empty while no board is connected
    uint64_t       session_ = 0;     // id of the current stream
    uint64_t       last_session_ = 0;
};

}  // namespace zion::orchestration
