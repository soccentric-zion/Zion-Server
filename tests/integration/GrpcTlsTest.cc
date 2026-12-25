// TLS on the board connection, with certificates made by the openssl command.
#include "grpc_server/GrpcServerRunner.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {

std::string slurp(const std::string& path) {
    std::ifstream in{path};
    return {std::istreambuf_iterator<char>{in}, {}};
}

class GrpcTlsTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir = (std::filesystem::temp_directory_path() / "zion-tls-XXXXXX").string();
        ASSERT_NE(mkdtemp(dir.data()), nullptr);
        const std::string cmd =
            "cd " + dir + " && exec >/dev/null 2>&1 && "
            "openssl req -x509 -newkey rsa:2048 -nodes -days 1 -subj /CN=ca "
            "-keyout ca.key -out ca.crt && "
            "for n in server board; do "
            "openssl req -newkey rsa:2048 -nodes -subj /CN=localhost -keyout $n.key -out $n.csr && "
            "echo subjectAltName=DNS:localhost > ext && "
            "openssl x509 -req -in $n.csr -CA ca.crt -CAkey ca.key -CAcreateserial -days 1 "
            "-extfile ext -out $n.crt || exit 1; done";
        ASSERT_EQ(std::system(cmd.c_str()), 0);
        net.grpc_listen = "127.0.0.1:0";
    }
    void TearDown() override { std::filesystem::remove_all(dir); }

    std::string file(const char* name) const { return dir + "/" + name; }

    // Whether a whole call goes through.
    static bool connects(int port, std::shared_ptr<grpc::ChannelCredentials> creds) {
        auto stub = acadia::stream::ClientService::NewStub(
            grpc::CreateChannel("localhost:" + std::to_string(port), creds));
        grpc::ClientContext ctx;
        ctx.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(3));
        auto stream = stub->Connect(&ctx);
        stream->WritesDone();
        acadia::stream::ServerMessage message;
        while (stream->Read(&message)) {}
        return stream->Finish().ok();
    }

    std::shared_ptr<grpc::ChannelCredentials> tls(bool with_certificate) const {
        grpc::SslCredentialsOptions ssl;
        ssl.pem_root_certs = slurp(file("ca.crt"));
        if (with_certificate) {
            ssl.pem_cert_chain = slurp(file("board.crt"));
            ssl.pem_private_key = slurp(file("board.key"));
        }
        return grpc::SslCredentials(ssl);
    }

    std::string dir;
    zion::NetworkSettings net;
    // Never called: the tests only connect.
    zion::LogService logs;
    zion::RunService runs;
    zion::TargetService targets;
    zion::ModuleRegistry registry;
    zion::orchestration::BoardService board{targets, runs, registry};
    zion::grpc::ClientServiceImpl service{logs, board};
};

TEST_F(GrpcTlsTest, ServesTlsFromTheFiles) {
    net.grpc_tls_cert = file("server.crt");
    net.grpc_tls_key = file("server.key");
    zion::grpc::GrpcServerRunner server{service, net};
    server.start();
    EXPECT_TRUE(connects(server.port(), tls(false)));
    EXPECT_FALSE(connects(server.port(), grpc::InsecureChannelCredentials()));
    server.shutdown();
}

TEST_F(GrpcTlsTest, WithACaTheBoardNeedsACertificate) {
    net.grpc_tls_cert = file("server.crt");
    net.grpc_tls_key = file("server.key");
    net.grpc_tls_ca = file("ca.crt");
    zion::grpc::GrpcServerRunner server{service, net};
    server.start();
    EXPECT_TRUE(connects(server.port(), tls(true)));
    EXPECT_FALSE(connects(server.port(), tls(false)));
    server.shutdown();
}

TEST_F(GrpcTlsTest, NeverFallsBackToPlaintext) {
    net.grpc_tls_cert = file("server.crt");
    EXPECT_THROW(zion::grpc::GrpcServerRunner(service, net).start(), std::runtime_error);
    net.grpc_tls_key = file("missing.key");
    EXPECT_THROW(zion::grpc::GrpcServerRunner(service, net).start(), std::runtime_error);
}

}  // namespace
