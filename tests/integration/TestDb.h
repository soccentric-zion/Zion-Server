#pragma once
// Connects the global DbClient to a throwaway PostgreSQL for integration tests.
// The database is wiped before each use: never point this at real data.
// Set ZION_TEST_DB_HOST (and PORT, NAME, USER, PASSWORD if they differ).
#include "config/Settings.h"
#include "db/DbClient.h"

#include <cstdlib>
#include <string>

namespace zion::test {

inline bool have_test_db() { return std::getenv("ZION_TEST_DB_HOST") != nullptr; }

// Leaves the database empty.
inline void connect_empty_db() {
    auto env = [](const char* var, const char* def) {
        const char* v = std::getenv(var);
        return std::string{v ? v : def};
    };
    DbSettings cfg;
    cfg.host      = env("ZION_TEST_DB_HOST", "localhost");
    cfg.port      = static_cast<uint16_t>(std::stoi(env("ZION_TEST_DB_PORT", "5432")));
    cfg.name      = env("ZION_TEST_DB_NAME", "zion");
    cfg.user      = env("ZION_TEST_DB_USER", "zion");
    cfg.password  = env("ZION_TEST_DB_PASSWORD", "");
    cfg.pool_size = 2;
    db::init_db_client(cfg);
    db::get_db_client()->execSqlSync("DROP SCHEMA public CASCADE");
    db::get_db_client()->execSqlSync("CREATE SCHEMA public");
}

}  // namespace zion::test
