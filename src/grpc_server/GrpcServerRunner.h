#pragma once
// grpc_server/GrpcServerRunner.h — owns and manages the gRPC server lifecycle.

#include "grpc_server/ClientServiceImpl.h"
#include "config/Settings.h"

#include <grpcpp/grpcpp.h>

#include <memory>
#include <string>

namespace zion::grpc {

class GrpcServerRunner {
public:
    GrpcServerRunner(ClientServiceImpl& client_service,
                     const NetworkSettings& net);

    // Starts listening; throws if it cannot, e.g. a TLS file cannot be read.
    void start();

    // Blocks until shutdown() is called.
    void wait();

    // The port listened on.
    int port() const { return port_; }

    // Signal graceful shutdown.
    void shutdown();

private:
    ClientServiceImpl&       client_service_;
    NetworkSettings          net_;
    std::unique_ptr<::grpc::Server> server_;
    int                      port_ = 0;
};

}  // namespace zion::grpc
