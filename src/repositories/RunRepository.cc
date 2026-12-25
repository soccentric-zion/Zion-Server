#include "repositories/RunRepository.h"
#include "db/DbClient.h"
#include "db/Query.h"
#include "util/Errors.h"

#include <drogon/orm/DbClient.h>
#include <spdlog/spdlog.h>

#include <sstream>

namespace zion {

namespace {
Run row_to_run(const drogon::orm::Row& r) {
    Run run;
    run.id                        = r["id"].as<std::string>();
    run.name                      = r["name"].as<std::string>();
    run.description               = r["description"].as<std::string>();
    run.test_config_snapshot_json = r["test_config_snapshot"].as<std::string>();
    run.mode                      = r["mode"].as<std::string>();
    run.status                    = r["status"].as<std::string>();
    run.started_at                = r["started_at"].isNull() ? "" : r["started_at"].as<std::string>();
    run.ended_at                  = r["ended_at"].isNull() ? "" : r["ended_at"].as<std::string>();
    run.error_message             = r["error_message"].isNull() ? "" : r["error_message"].as<std::string>();
    run.tags_json                 = r["tags"].as<std::string>();
    run.notes                     = r["notes"].as<std::string>();
    run.baseline_flag             = r["baseline_flag"].as<bool>();
    run.attached_files_json       = r["attached_files"].as<std::string>();
    run.created_at                = r["created_at"].as<std::string>();
    run.created_by                = r["created_by"].isNull() ? "" : r["created_by"].as<std::string>();
    return run;
}
}  // namespace

Run RunRepository::create(const Run& r) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "INSERT INTO runs (name, description, test_config_snapshot, mode, status,"
        "  tags, notes, baseline_flag, attached_files, created_by)"
        " VALUES ($1, $2, $3::JSONB, $4, $5, $6::JSONB, $7, $8, $9::JSONB, $10::UUID)"
        " RETURNING id,  name,  description,  test_config_snapshot::TEXT,  mode,  status, "
        "  started_at::TEXT,  ended_at::TEXT,  error_message,  tags::TEXT,  notes, "
        "  baseline_flag,  attached_files::TEXT,  created_at::TEXT,  created_by::TEXT", 
        r.name.c_str(),  r.description.c_str(), 
        r.test_config_snapshot_json.empty() ? "{}" : r.test_config_snapshot_json.c_str(), 
        r.mode.c_str(),  r.status.empty() ? "queued" : r.status.c_str(), 
        r.tags_json.empty() ? "[]" : r.tags_json.c_str(), 
        r.notes.c_str(),  r.baseline_flag, 
        r.attached_files_json.empty() ? "[]" : r.attached_files_json.c_str(), 
        db::or_null(r.created_by));
    return row_to_run(rows[0]);
}

std::optional<Run> RunRepository::find_by_id(const std::string& id) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "SELECT id,  name,  description,  test_config_snapshot::TEXT,  mode,  status, "
        "  started_at::TEXT,  ended_at::TEXT,  error_message,  tags::TEXT,  notes, "
        "  baseline_flag,  attached_files::TEXT,  created_at::TEXT,  created_by::TEXT"
        " FROM runs WHERE id = $1::UUID", 
        id.c_str());
    if (rows.empty()) return std::nullopt;
    return row_to_run(rows[0]);
}

std::vector<Run> RunRepository::list(const RunFilter& f) {
    auto db = db::get_db_client();
    std::ostringstream sql;
    std::vector<std::string> params;
    int p = 1;

    sql << "SELECT id, name, description, test_config_snapshot::TEXT, mode, status,"
           "  started_at::TEXT, ended_at::TEXT, error_message, tags::TEXT, notes,"
           "  baseline_flag, attached_files::TEXT, created_at::TEXT, created_by::TEXT"
           " FROM runs WHERE 1=1";

    if (!f.status.empty()) { sql << " AND status = $" << p++; params.push_back(f.status); }
    if (!f.mode.empty())   { sql << " AND mode = $"   << p++; params.push_back(f.mode); }
    if (!f.from_ts.empty()){ sql << " AND started_at >= $" << p++; params.push_back(f.from_ts); }
    if (!f.to_ts.empty())  { sql << " AND started_at <= $" << p++; params.push_back(f.to_ts); }
    if (!f.search.empty()) {
        sql << " AND (name ILIKE $" << p << " OR description ILIKE $" << p << ")";
        params.push_back("%" + f.search + "%");
        ++p;
    }

    sql << " ORDER BY created_at DESC LIMIT " << f.limit << " OFFSET " << f.offset;
    auto rows = db::exec_params(db, sql.str(), params);

    std::vector<Run> out;
    for (const auto& r : rows) out.push_back(row_to_run(r));
    return out;
}

void RunRepository::update_status(const std::string& id, const std::string& status,
                                  const std::string& error_message) {
    auto db = db::get_db_client();
    db->execSqlSync(
        "UPDATE runs SET status=$1,  error_message=NULLIF($2,'') WHERE id=$3::UUID", 
        status.c_str(),  error_message.c_str(),  id.c_str());
}

void RunRepository::set_started(const std::string& id) {
    auto db = db::get_db_client();
    db->execSqlSync(
        "UPDATE runs SET status='running',  started_at=NOW() WHERE id=$1::UUID",  id.c_str());
}

bool RunRepository::set_ended(const std::string& id, const std::string& status,
                              const std::string& error_message) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "UPDATE runs SET status=$1,  ended_at=NOW(),  error_message=NULLIF($2,'')"
        " WHERE id=$3::UUID AND status IN ('queued','running','paused')"
        " RETURNING id",
        status.c_str(),  error_message.c_str(),  id.c_str());
    return !rows.empty();
}

void RunRepository::add_module(const std::string& run_id, const std::string& module_id) {
    db::get_db_client()->execSqlSync(
        "INSERT INTO run_modules (run_id, module_id) VALUES ($1::UUID, $2)",
        run_id.c_str(), module_id.c_str());
}

bool RunRepository::finish_module(const std::string& run_id, const std::string& module_id) {
    auto rows = db::get_db_client()->execSqlSync(
        "UPDATE run_modules SET finished=TRUE"
        " WHERE run_id=$1::UUID AND module_id=$2 AND NOT finished RETURNING module_id",
        run_id.c_str(), module_id.c_str());
    return !rows.empty();
}

std::vector<std::string> RunRepository::unfinished_modules(const std::string& run_id) {
    auto rows = db::get_db_client()->execSqlSync(
        "SELECT module_id FROM run_modules WHERE run_id=$1::UUID AND NOT finished"
        " ORDER BY module_id",
        run_id.c_str());
    std::vector<std::string> out;
    for (const auto& r : rows) out.push_back(r[0].as<std::string>());
    return out;
}

bool RunRepository::has_modules(const std::string& run_id) {
    auto rows = db::get_db_client()->execSqlSync(
        "SELECT 1 FROM run_modules WHERE run_id=$1::UUID LIMIT 1", run_id.c_str());
    return !rows.empty();
}

namespace {
// What the clean-up may touch. Numbers are inlined: they are ints.
const std::string kRemovable =
    "runs.status IN ('completed','failed','cancelled') AND NOT runs.baseline_flag";
}  // namespace

std::vector<std::string> RunRepository::expired(int days) {
    auto rows = db::get_db_client()->execSqlSync(
        "SELECT id FROM runs WHERE " + kRemovable +
        " AND COALESCE(ended_at, created_at) < NOW() - INTERVAL '1 day' * " +
        std::to_string(days));
    std::vector<std::string> ids;
    for (const auto& r : rows) ids.push_back(r["id"].as<std::string>());
    return ids;
}

std::vector<std::pair<std::string, int>> RunRepository::trim_results(int keep) {
    auto rows = db::get_db_client()->execSqlSync(
        "WITH old AS ("
        "  SELECT id, run_id FROM ("
        "    SELECT results.id, results.run_id, row_number() OVER ("
        "      PARTITION BY results.run_id ORDER BY results.timestamp DESC, results.id DESC) AS n"
        "    FROM results JOIN runs ON runs.id = results.run_id"
        "    WHERE results.parent_id IS NULL AND " + kRemovable +
        "  ) numbered WHERE n > " + std::to_string(keep) +
        "), gone AS (DELETE FROM results WHERE id IN (SELECT id FROM old)) "
        "SELECT run_id, COUNT(*) AS removed FROM old GROUP BY run_id");
    std::vector<std::pair<std::string, int>> out;
    for (const auto& r : rows) {
        out.emplace_back(r["run_id"].as<std::string>(), r["removed"].as<int>());
    }
    return out;
}

bool RunRepository::has_failed_results(const std::string& run_id) {
    auto rows = db::get_db_client()->execSqlSync(
        "SELECT 1 FROM results WHERE run_id=$1::UUID AND status IN (2, 3, 4) LIMIT 1",
        run_id.c_str());
    return !rows.empty();
}

void RunRepository::update_notes(const std::string& id, const std::string& notes) {
    auto db = db::get_db_client();
    db->execSqlSync("UPDATE runs SET notes=$1 WHERE id=$2::UUID",  notes.c_str(),  id.c_str());
}

void RunRepository::update_tags(const std::string& id, const std::string& tags_json) {
    auto db = db::get_db_client();
    db->execSqlSync("UPDATE runs SET tags=$1::JSONB WHERE id=$2::UUID",  tags_json.c_str(),  id.c_str());
}

void RunRepository::set_baseline(const std::string& id, const std::string& mode) {
    auto db = db::get_db_client();
    // Clear existing baseline for this mode, then set the new one
    db->execSqlSync(
        "UPDATE runs SET baseline_flag=FALSE WHERE mode=$1 AND baseline_flag=TRUE",  mode.c_str());
    db->execSqlSync(
        "UPDATE runs SET baseline_flag=TRUE WHERE id=$1::UUID",  id.c_str());
}

void RunRepository::remove(const std::string& id) {
    auto db = db::get_db_client();
    db->execSqlSync("DELETE FROM runs WHERE id=$1::UUID",  id.c_str());
}

}  // namespace zion
