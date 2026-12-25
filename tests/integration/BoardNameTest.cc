// The board's hostname and model from its hello. Requires a real PostgreSQL
// instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "orchestration/BoardService.h"
#include <gtest/gtest.h>

TEST(BoardNameTest, TheHelloNamesTheBoard) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    zion::TargetService targets;
    zion::RunService runs;
    zion::ModuleRegistry registry;
    zion::orchestration::BoardService board{targets, runs, registry};
    const auto write = [](const acadia::stream::ServerMessage&) { return true; };

    acadia::stream::HelloReport hello;
    hello.set_board_id("board-1");
    hello.set_hostname("kria.local");
    hello.set_model("ZynqMP KV260");
    board.connect(hello, write);
    EXPECT_EQ(targets.get_board()->hostname, "kria.local");
    EXPECT_EQ(targets.get_board()->model, "ZynqMP KV260");

    // A Client that says nothing changes nothing.
    hello.clear_hostname();
    hello.clear_model();
    board.connect(hello, write);
    EXPECT_EQ(targets.get_board()->hostname, "kria.local");
    EXPECT_EQ(targets.get_board()->model, "ZynqMP KV260");

    hello.set_hostname("bench");
    board.connect(hello, write);
    EXPECT_EQ(targets.get_board()->hostname, "bench");
    EXPECT_EQ(targets.get_board()->model, "ZynqMP KV260");
}
