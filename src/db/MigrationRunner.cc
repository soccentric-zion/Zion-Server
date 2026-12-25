#include "db/MigrationRunner.h"
#include "db/DbClient.h"

#include <drogon/orm/DbClient.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace zion::db {

namespace fs = std::filesystem;

MigrationRunner::MigrationRunner(std::string migrations_dir)
    : migrations_dir_(std::move(migrations_dir)) {}

namespace {

std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

// Splits a migration file into single statements. Comment lines are dropped
// first, so a comment above a statement does not hide it. BEGIN and COMMIT are
// dropped too: apply() runs the whole file in its own transaction.
std::vector<std::string> split_statements(const std::string& sql) {
    std::vector<std::string> out;
    std::string stmt;

    auto flush = [&] {
        std::string s = trim(stmt);
        stmt.clear();
        if (!s.empty() && s.back() == ';') s.pop_back();
        if (!s.empty() && s != "BEGIN" && s != "COMMIT") out.push_back(std::move(s));
    };

    std::istringstream lines{sql};
    std::string line;
    while (std::getline(lines, line)) {
        const std::string t = trim(line);
        if (t.rfind("--", 0) == 0) continue;
        stmt += line + "\n";
        if (!t.empty() && t.back() == ';') flush();
    }
    flush();
    return out;
}

// Runs one migration file and records it, all in one transaction.
void apply(const drogon::orm::DbClientPtr& db,
           const std::string& version,
           const std::string& sql) {
    auto committed = std::make_shared<std::promise<bool>>();
    auto result = committed->get_future();
    try {
        auto tx = db->newTransaction(
            [committed](bool ok) { committed->set_value(ok); });
        for (const auto& stmt : split_statements(sql)) {
            tx->execSqlSync(stmt);
        }
        tx->execSqlSync(
            "INSERT INTO schema_migrations (version) VALUES ($1) "
            "ON CONFLICT (version) DO NOTHING",
            version);
    } catch (const drogon::orm::DrogonDbException& e) {
        throw std::runtime_error(
            "MigrationRunner: migration " + version + " failed: " + e.base().what());
    }
    // The transaction commits when it goes out of scope above.
    if (!result.get()) {
        throw std::runtime_error("MigrationRunner: commit of " + version + " failed");
    }
}

}  // namespace

void MigrationRunner::run() {
    auto db = get_db_client();

    // Ensure the migrations tracking table exists.
    {
        auto result = db->execSqlSync(
            "CREATE TABLE IF NOT EXISTS schema_migrations ("
            "  version    TEXT        NOT NULL PRIMARY KEY,"
            "  applied_at TIMESTAMPTZ NOT NULL DEFAULT NOW()"
            ")");
        (void)result;
    }

    // Fetch already-applied versions.
    std::set<std::string> applied;
    {
        auto rows = db->execSqlSync("SELECT version FROM schema_migrations ORDER BY version");
        for (const auto& row : rows) {
            applied.insert(row["version"].as<std::string>());
        }
    }

    // Collect and sort migration files.
    std::vector<fs::path> files;
    if (!fs::is_directory(migrations_dir_)) {
        throw std::runtime_error("MigrationRunner: no migrations directory at '" +
                                 migrations_dir_ + "'");
    }
    for (const auto& entry : fs::directory_iterator(migrations_dir_)) {
        if (entry.is_regular_file() && entry.path().extension() == ".sql") {
            files.push_back(entry.path());
        }
    }
    if (files.empty()) {
        throw std::runtime_error("MigrationRunner: no .sql files in '" +
                                 migrations_dir_ + "'");
    }
    std::sort(files.begin(), files.end());

    int applied_count = 0;
    for (const auto& file : files) {
        std::string version = file.stem().string();

        if (applied.count(version)) {
            spdlog::debug("MigrationRunner: skip {} (already applied)", version);
            continue;
        }

        // Read the SQL file.
        std::ifstream f{file};
        if (!f.is_open()) {
            throw std::runtime_error(
                "MigrationRunner: cannot open migration file: " + file.string());
        }
        std::ostringstream ss;
        ss << f.rdbuf();
        std::string sql = ss.str();

        spdlog::info("MigrationRunner: applying {}", version);
        apply(db, version, sql);

        ++applied_count;
        spdlog::info("MigrationRunner: applied {}", version);
    }

    spdlog::info("MigrationRunner: {} migration(s) applied, {} already up to date",
                 applied_count, static_cast<int>(applied.size()));
}

}  // namespace zion::db
