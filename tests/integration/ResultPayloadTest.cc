// A saved result payload must read back byte for byte.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "repositories/ResultRepository.h"
#include <gtest/gtest.h>
#include <string>
#include <vector>

TEST(ResultPayloadTest, KeepsEveryByte) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    zion::db::get_db_client()->execSqlSync(
        "INSERT INTO runs (id) VALUES ('00000000-0000-0000-0000-000000000002')");

    zion::Result in;
    in.run_id    = "00000000-0000-0000-0000-000000000002";
    in.module_id = "cpu";
    in.mode      = "single_shot";
    in.status    = 1;
    for (int b = 0; b < 512; ++b) in.payload_bytes.push_back(static_cast<char>(b % 256));

    zion::ResultRepository repo;
    const auto saved = repo.insert(in);
    EXPECT_EQ(saved.payload_bytes, in.payload_bytes);
    const auto read = repo.find_by_id(saved.id);
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(read->payload_bytes, in.payload_bytes);

    in.payload_bytes.clear();
    EXPECT_TRUE(repo.insert(in).payload_bytes.empty());
}
