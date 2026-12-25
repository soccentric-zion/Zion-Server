// The board is online only while its Client stream is open.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "orchestration/BoardService.h"
#include <gtest/gtest.h>

class BoardServiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
        hello.set_board_id("board-1");
        hello.set_client_version("1.0");
        hello.set_hal_version("2.0");
        hello.set_os_version("3.0");
    }

    static bool write(const acadia::stream::ServerMessage&) { return true; }

    zion::TargetService targets;
    acadia::stream::HelloReport hello;
};

TEST_F(BoardServiceTest, OnlineWhileConnected) {
    zion::orchestration::BoardService board{targets};
    const auto first = board.connect(hello, write);
    auto row = targets.get_board();
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(row->name, "board-1");
    EXPECT_EQ(row->status, "online");
    EXPECT_EQ(row->client_version, "1.0");
    EXPECT_EQ(row->hal_version, "2.0");
    EXPECT_EQ(row->os_version, "3.0");

    // A reconnect replaces the stream; the old one ending changes nothing.
    const auto second = board.connect(hello, write);
    board.disconnect(first);
    EXPECT_EQ(targets.get_board()->status, "online");

    board.disconnect(second);
    EXPECT_EQ(targets.get_board()->status, "offline");
}
