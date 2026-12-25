#include "grpc_server/ClientServiceImpl.h"
#include <spdlog/spdlog.h>

#include <chrono>
#include <mutex>

namespace zion::grpc {

ClientServiceImpl::ClientServiceImpl(LogService& log_svc,
                                     orchestration::BoardService& board)
    : log_svc_(log_svc), board_(board) {}

// ── Handle a LogBatch ────────────────────────────────────────────────────────

void ClientServiceImpl::handle_log_batch(const acadia::stream::LogBatch& batch) {
    for (const auto& line : batch.lines()) {
        LogEntry e;
        e.run_id   = orchestration::run_id_of(
            line.run_id().empty() ? batch.run_id() : line.run_id());
        e.source   = line.source();
        e.severity = line.level();
        e.message  = line.text();
        log_svc_.ingest(e);
    }
}

// ── Connect (bidi stream) ─────────────────────────────────────────────────────

::grpc::Status ClientServiceImpl::Connect(
    ::grpc::ServerContext* ctx,
    ::grpc::ServerReaderWriter<acadia::stream::ServerMessage,
                                acadia::stream::ClientMessage>* stream) {

    // The board service writes from REST threads while this thread sends acks.
    std::mutex write_mutex;
    auto write = [stream, &write_mutex](const acadia::stream::ServerMessage& m) {
        std::lock_guard lock{write_mutex};
        return stream->Write(m);
    };
    uint64_t session = 0;

    acadia::stream::ClientMessage msg;
    while (!ctx->IsCancelled() && stream->Read(&msg)) {
        switch (msg.payload_case()) {
        case acadia::stream::ClientMessage::kHello: {
            const auto& hello = msg.hello();
            spdlog::info("client_svc: HelloReport board_id={} client_ver={}",
                         hello.board_id(), hello.client_version());
            session = board_.connect(hello, write);
            break;
        }

        case acadia::stream::ClientMessage::kResultBatch: {
            const auto& batch = msg.result_batch();
            if (!board_.on_result_batch(batch)) break;  // sent again later

            acadia::stream::ServerMessage ack_msg;
            auto* ack = ack_msg.mutable_batch_ack();
            ack->set_run_id(batch.run_id());
            ack->set_batch_seq(batch.batch_seq());
            if (!write(ack_msg)) {
                spdlog::warn("client_svc: failed to send BatchAck run_id={}", batch.run_id());
            }
            break;
        }

        case acadia::stream::ClientMessage::kLogBatch: {
            const auto& batch = msg.log_batch();
            try {
                handle_log_batch(batch);
            } catch (const std::exception& e) {
                spdlog::error("client_svc: storing logs failed: {}", e.what());
                break;  // not acknowledged: sent again later
            }

            // Send LogBatchAck.
            acadia::stream::ServerMessage ack_msg;
            auto* ack = ack_msg.mutable_log_batch_ack();
            ack->set_run_id(batch.run_id());
            ack->set_batch_seq(batch.batch_seq());
            if (!write(ack_msg)) {
                spdlog::warn("client_svc: failed to send LogBatchAck run_id={}", batch.run_id());
            }
            break;
        }

        case acadia::stream::ClientMessage::kStateReport: {
            // Heartbeat; no response required.
            board_.heartbeat(session);
            spdlog::debug("client_svc: StateReport board_id={}",
                          msg.state_report().board_id());
            break;
        }

        case acadia::stream::ClientMessage::kConfigureAck: {
            const auto& ack = msg.configure_ack();
            if (!ack.ok()) {
                spdlog::warn("client_svc: ConfigureAck NACK run_id={} field={} error={}",
                             ack.run_id(), ack.field(), ack.error());
            }
            break;
        }

        default:
            spdlog::debug("client_svc: unknown payload_case={}", msg.payload_case());
            break;
        }
    }

    board_.disconnect(session);

    spdlog::info("client_svc: stream ended (cancelled={})", ctx->IsCancelled());
    return ::grpc::Status::OK;
}

}  // namespace zion::grpc
