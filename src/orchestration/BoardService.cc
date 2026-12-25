#include "orchestration/BoardService.h"

#include <spdlog/spdlog.h>

namespace zion::orchestration {

BoardService::BoardService(TargetService& targets) : targets_(targets) {}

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
                        hello.os_version());
    writer_  = std::move(writer);
    session_ = ++last_session_;
    spdlog::info("board: {} connected", hello.board_id());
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

}  // namespace zion::orchestration
