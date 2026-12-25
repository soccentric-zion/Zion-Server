#pragma once
// grpc_server/ClientServiceImpl.h — implements the acadia::stream::ClientService bidi stream.
//
// The Client (on-target device) sends ClientMessage frames over a single persistent stream.
// This implementation:
//   - TestResultBatch → BoardService stores it, then BatchAck is sent.
//   - LogBatch → LogService, then LogBatchAck.
//   - HelloReport → registers the board; BoardService then sends runs on this
//     stream.
// Results are stored on the reading thread, so a slow database slows the Client.

#include "orchestration/BoardService.h"
#include "services/LogService.h"

#include "client_service.grpc.pb.h"
#include "client_service.pb.h"
#include "common.pb.h"

#include <grpcpp/grpcpp.h>

#include <atomic>
#include <memory>
#include <string>
#include <thread>

namespace zion::grpc {

class ClientServiceImpl final
    : public acadia::stream::ClientService::Service {
public:
    ClientServiceImpl(LogService& log_svc, orchestration::BoardService& board);

    ::grpc::Status Connect(
        ::grpc::ServerContext*                                                    ctx,
        ::grpc::ServerReaderWriter<acadia::stream::ServerMessage,
                                   acadia::stream::ClientMessage>* stream) override;

private:
    LogService& log_svc_;
    orchestration::BoardService& board_;

    // Process a single LogBatch.
    void handle_log_batch(const acadia::stream::LogBatch& batch);
};

}  // namespace zion::grpc
