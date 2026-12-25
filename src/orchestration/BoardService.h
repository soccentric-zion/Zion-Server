#pragma once
// orchestration/BoardService.h — the one board and its open Client stream.

#include "services/TargetService.h"

#include "client_service.pb.h"

#include <cstdint>
#include <functional>
#include <mutex>

namespace zion::orchestration {

class BoardService {
public:
    // Writes one message to the board's stream; false once the stream is gone.
    using Writer = std::function<bool(const acadia::stream::ServerMessage&)>;

    explicit BoardService(TargetService& targets);

    // The board said hello on a new stream. The newest stream wins.
    // Returns the id to pass to disconnect() and heartbeat().
    uint64_t connect(const acadia::stream::HelloReport& hello, Writer writer);

    // The stream ended. The writer is not used after this returns.
    void disconnect(uint64_t session);

    void heartbeat(uint64_t session);

private:
    TargetService& targets_;
    std::mutex     mutex_;
    Writer         writer_;          // empty while no board is connected
    uint64_t       session_ = 0;     // id of the current stream
    uint64_t       last_session_ = 0;
};

}  // namespace zion::orchestration
