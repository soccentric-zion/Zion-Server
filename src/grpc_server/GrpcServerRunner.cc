#include "grpc_server/GrpcServerRunner.h"

#include <spdlog/spdlog.h>
#include <grpcpp/server_builder.h>
#include <chrono>
#include <stdexcept>

namespace zion::grpc {

GrpcServerRunner::GrpcServerRunner(HalServiceImpl&    hal_service,
                                    ClientServiceImpl& client_service,
                                    const NetworkSettings& net)
    : hal_service_(hal_service),
      client_service_(client_service),
      net_(net) {}

void GrpcServerRunner::start() {
    ::grpc::ServerBuilder builder;
    builder.AddListeningPort(net_.grpc_listen,
                             ::grpc::InsecureServerCredentials());
    builder.RegisterService(&hal_service_);
    builder.RegisterService(&client_service_);

    // Ping an idle Client, so a board that lost power or network is noticed
    // within 10 seconds.
    builder.AddChannelArgument(GRPC_ARG_KEEPALIVE_TIME_MS, 5000);
    builder.AddChannelArgument(GRPC_ARG_KEEPALIVE_TIMEOUT_MS, 4000);
    builder.AddChannelArgument(GRPC_ARG_HTTP2_MAX_PINGS_WITHOUT_DATA, 0);

    builder.SetMaxReceiveMessageSize(32 * 1024 * 1024);  // 32 MiB
    builder.SetMaxSendMessageSize(32 * 1024 * 1024);

    server_ = builder.BuildAndStart();
    if (!server_) {
        throw std::runtime_error("Failed to start gRPC server on " + net_.grpc_listen);
    }
    spdlog::info("gRPC server listening on {} (HalService + ClientService)", net_.grpc_listen);
    server_->Wait();
}

void GrpcServerRunner::shutdown() {
    if (server_) {
        spdlog::info("gRPC server shutting down");
        // The Client's stream never ends by itself: cancel it after a moment.
        server_->Shutdown(std::chrono::system_clock::now() + std::chrono::seconds(2));
    }
}

}  // namespace zion::grpc
