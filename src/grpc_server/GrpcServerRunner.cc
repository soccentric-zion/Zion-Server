#include "grpc_server/GrpcServerRunner.h"

#include <spdlog/spdlog.h>
#include <grpcpp/server_builder.h>
#include <chrono>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace zion::grpc {

namespace {

std::string read_file(const std::string& path) {
    std::ifstream in{path, std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, {}};
    if (!in || text.empty()) {
        throw std::runtime_error("Cannot read the TLS file " + path);
    }
    return text;
}

// Never falls back to plaintext: asking for TLS in part is an error.
std::shared_ptr<::grpc::ServerCredentials> credentials(const NetworkSettings& net) {
    if (net.grpc_tls_cert.empty() && net.grpc_tls_key.empty() && net.grpc_tls_ca.empty()) {
        return ::grpc::InsecureServerCredentials();
    }
    if (net.grpc_tls_cert.empty() || net.grpc_tls_key.empty()) {
        throw std::runtime_error(
            "TLS needs both ZION_GRPC_TLS_CERT and ZION_GRPC_TLS_KEY");
    }
    ::grpc::SslServerCredentialsOptions ssl;
    ssl.pem_key_cert_pairs.push_back(
        {read_file(net.grpc_tls_key), read_file(net.grpc_tls_cert)});
    if (!net.grpc_tls_ca.empty()) {
        ssl.pem_root_certs = read_file(net.grpc_tls_ca);
        ssl.client_certificate_request =
            GRPC_SSL_REQUEST_AND_REQUIRE_CLIENT_CERTIFICATE_AND_VERIFY;
    }
    return ::grpc::SslServerCredentials(ssl);
}

}  // namespace

GrpcServerRunner::GrpcServerRunner(ClientServiceImpl& client_service,
                                    const NetworkSettings& net)
    : client_service_(client_service),
      net_(net) {}

void GrpcServerRunner::start() {
    ::grpc::ServerBuilder builder;
    builder.AddListeningPort(net_.grpc_listen, credentials(net_), &port_);
    builder.RegisterService(&client_service_);

    // Ping an idle Client, so a board that lost power or network is noticed
    // within 10 seconds.
    builder.AddChannelArgument(GRPC_ARG_KEEPALIVE_TIME_MS, 5000);
    builder.AddChannelArgument(GRPC_ARG_KEEPALIVE_TIMEOUT_MS, 4000);
    builder.AddChannelArgument(GRPC_ARG_HTTP2_MAX_PINGS_WITHOUT_DATA, 0);

    builder.SetMaxReceiveMessageSize(32 * 1024 * 1024);  // 32 MiB
    builder.SetMaxSendMessageSize(32 * 1024 * 1024);

    server_ = builder.BuildAndStart();
    if (!server_ || port_ == 0) {
        throw std::runtime_error("Failed to start gRPC server on " + net_.grpc_listen);
    }
    spdlog::info("gRPC server listening on {} (ClientService, {})", net_.grpc_listen,
                 net_.grpc_tls_cert.empty() ? "plaintext" : "TLS");
}

void GrpcServerRunner::wait() {
    if (server_) server_->Wait();
}

void GrpcServerRunner::shutdown() {
    if (server_) {
        spdlog::info("gRPC server shutting down");
        // The Client's stream never ends by itself: cancel it after a moment.
        server_->Shutdown(std::chrono::system_clock::now() + std::chrono::seconds(2));
    }
}

}  // namespace zion::grpc
