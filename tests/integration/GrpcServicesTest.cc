// The gRPC port serves the board's Client only: nothing on it can record a
// test result without running one.
#include "grpc_server/GrpcServerRunner.h"
#include <grpcpp/generic/generic_stub.h>
#include <gtest/gtest.h>
#include <thread>

namespace {

grpc::StatusCode call(const std::string& address, const std::string& method) {
    grpc::GenericStub stub{grpc::CreateChannel(address, grpc::InsecureChannelCredentials())};
    grpc::ClientContext ctx;
    ctx.set_wait_for_ready(true);
    ctx.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(10));
    grpc::CompletionQueue cq;
    grpc::ByteBuffer request, response;
    grpc::Status status;
    auto rpc = stub.PrepareUnaryCall(&ctx, method, request, &cq);
    rpc->StartCall();
    rpc->Finish(&response, &status, &cq);
    void* tag = nullptr;
    bool ok = false;
    cq.Next(&tag, &ok);
    return status.error_code();
}

}  // namespace

TEST(GrpcServicesTest, NoHalService) {
    zion::LogService logs;
    zion::TargetService targets;
    zion::RunService runs;
    zion::ModuleRegistry registry;
    zion::orchestration::BoardService board{targets, runs, registry};
    zion::grpc::ClientServiceImpl client{logs, board};
    zion::NetworkSettings net;
    net.grpc_listen = "127.0.0.1:50987";
    zion::grpc::GrpcServerRunner runner{client, net};
    std::thread server{[&] { runner.start(); }};

    EXPECT_EQ(call(net.grpc_listen, "/hal.HalService/RunSingleShot"),
              grpc::StatusCode::UNIMPLEMENTED);
    runner.shutdown();
    server.join();
}
