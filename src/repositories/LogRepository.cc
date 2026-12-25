#include "repositories/LogRepository.h"
#include "util/Errors.h"
#include "db/DbClient.h"
#include "db/Query.h"

#include <drogon/orm/DbClient.h>

namespace zion {

namespace {
LogEntry row_to_log(const drogon::orm::Row& r) {
    return LogEntry{
        r["id"].as<std::string>(),
        r["source"].as<std::string>(),
        r["severity"].as<std::string>(),
        r["timestamp"].as<std::string>(),
        r["message"].as<std::string>(),
        r["metadata"].as<std::string>(),
        r["run_id"].isNull() ? "" : r["run_id"].as<std::string>()
    };
}
}  // namespace

LogEntry LogRepository::insert(const LogEntry& e) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "INSERT INTO log_entries (source, severity, message, metadata, run_id, timestamp)"
        // A line of a deleted run is kept, without the run.
        " VALUES ($1, $2, $3, $4::JSONB, (SELECT id FROM runs WHERE id = $5::UUID),"
        "   COALESCE(to_timestamp(NULLIF($6::BIGINT, 0) / 1000000.0), NOW()))"
        " RETURNING id,  source,  severity,  timestamp::TEXT,  message,  metadata::TEXT, "
        "  run_id::TEXT", 
        e.source.c_str(),  e.severity.c_str(),  e.message.c_str(), 
        e.metadata_json.empty() ? "{}" : e.metadata_json.c_str(), 
        db::or_null(e.run_id), e.time_us);
    return row_to_log(rows[0]);
}

namespace {

// The WHERE clause of a filter; appends its values to params.
std::string where(const LogFilter& f, std::vector<std::string>& params) {
    std::ostringstream sql;
    int p = static_cast<int>(params.size()) + 1;
    sql << " WHERE 1=1";

    if (!f.source.empty())   { sql << " AND source=$"   << p++; params.push_back(f.source); }
    if (!f.severity.empty()) { sql << " AND severity=$" << p++; params.push_back(f.severity); }
    if (!f.from_ts.empty())  { sql << " AND timestamp>=$"<< p++; params.push_back(f.from_ts); }
    if (!f.to_ts.empty())    { sql << " AND timestamp<=$"<< p++; params.push_back(f.to_ts); }
    if (!f.run_id.empty())   { sql << " AND run_id=$"   << p++ << "::UUID"; params.push_back(f.run_id); }
    if (!f.query.empty())    {
        sql << " AND to_tsvector('english', message) @@ plainto_tsquery('english', $" << p++ << ")";
        params.push_back(f.query);
    }
    return sql.str();
}

}  // namespace

std::vector<LogEntry> LogRepository::list(const LogFilter& f) {
    auto db = db::get_db_client();
    std::vector<std::string> params;
    std::ostringstream sql;
    sql << "SELECT id, source, severity, timestamp::TEXT, message, metadata::TEXT,"
           "  run_id::TEXT FROM log_entries" << where(f, params);

    sql << " ORDER BY timestamp DESC LIMIT " << f.limit << " OFFSET " << f.offset;
    auto rows = db::exec_params(db, sql.str(), params);

    std::vector<LogEntry> out;
    for (const auto& r : rows) out.push_back(row_to_log(r));
    return out;
}

int64_t LogRepository::count(const LogFilter& f) {
    auto db = db::get_db_client();
    std::vector<std::string> params;
    const std::string sql = "SELECT COUNT(*) FROM log_entries" + where(f, params);
    auto rows = db::exec_params(db, sql, params);
    return rows[0][0].as<int64_t>();
}

LogBookmark LogRepository::create_bookmark(const std::string& user_id,
                                            const std::string& log_id,
                                            const std::string& note) {
    auto db = db::get_db_client();
    // Inserts nothing when there is no such log line, or it is bookmarked already.
    auto rows = db->execSqlSync(
        "INSERT INTO log_bookmarks (user_id, log_id, note)"
        " SELECT $1::UUID, id, $3 FROM log_entries WHERE id=$2::UUID"
        " ON CONFLICT (user_id, log_id) DO NOTHING"
        " RETURNING id,  user_id::TEXT,  log_id::TEXT,  note,  created_at::TEXT", 
        user_id.c_str(),  log_id.c_str(),  note.c_str());
    if (rows.empty()) {
        if (db->execSqlSync("SELECT 1 FROM log_entries WHERE id=$1::UUID", log_id.c_str()).empty()) {
            throw NotFoundError("log entry " + log_id);
        }
        throw ConflictError("log entry " + log_id + " is already bookmarked");
    }
    const auto& r = rows[0];
    return LogBookmark{
        r["id"].as<std::string>(),
        r["user_id"].as<std::string>(),
        r["log_id"].as<std::string>(),
        r["note"].as<std::string>(),
        r["created_at"].as<std::string>()
    };
}

std::vector<LogBookmark> LogRepository::list_bookmarks(const std::string& user_id) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "SELECT id,  user_id::TEXT,  log_id::TEXT,  note,  created_at::TEXT"
        " FROM log_bookmarks WHERE user_id=$1::UUID ORDER BY created_at DESC", 
        user_id.c_str());
    std::vector<LogBookmark> out;
    for (const auto& r : rows) {
        out.push_back({
            r["id"].as<std::string>(),
            r["user_id"].as<std::string>(),
            r["log_id"].as<std::string>(),
            r["note"].as<std::string>(),
            r["created_at"].as<std::string>()
        });
    }
    return out;
}

void LogRepository::remove_bookmark(const std::string& id, const std::string& user_id) {
    auto db = db::get_db_client();
    const auto done = db->execSqlSync(
        "DELETE FROM log_bookmarks WHERE id=$1::UUID AND user_id=NULLIF($2,'')::UUID",
        id.c_str(), user_id.c_str());
    if (done.affectedRows() == 0) throw NotFoundError("bookmark " + id);
}

SavedLogView LogRepository::create_view(const std::string& user_id,
                                         const std::string& name,
                                         const std::string& filters_json) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "INSERT INTO saved_log_views (user_id, name, filters)"
        " VALUES ($1::UUID, $2, $3::JSONB)"
        " RETURNING id,  user_id::TEXT,  name,  filters::TEXT,  created_at::TEXT", 
        user_id.c_str(),  name.c_str(),  filters_json.empty() ? "{}" : filters_json.c_str());
    const auto& r = rows[0];
    return SavedLogView{
        r["id"].as<std::string>(),
        r["user_id"].as<std::string>(),
        r["name"].as<std::string>(),
        r["filters"].as<std::string>(),
        r["created_at"].as<std::string>()
    };
}

std::vector<SavedLogView> LogRepository::list_views(const std::string& user_id) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "SELECT id,  user_id::TEXT,  name,  filters::TEXT,  created_at::TEXT"
        " FROM saved_log_views WHERE user_id=$1::UUID ORDER BY created_at DESC", 
        user_id.c_str());
    std::vector<SavedLogView> out;
    for (const auto& r : rows) {
        out.push_back({
            r["id"].as<std::string>(),
            r["user_id"].as<std::string>(),
            r["name"].as<std::string>(),
            r["filters"].as<std::string>(),
            r["created_at"].as<std::string>()
        });
    }
    return out;
}

bool LogRepository::has_batch(const std::string& run_id, int64_t batch_seq,
                              int64_t first_time_us) {
    return !db::get_db_client()->execSqlSync(
        "SELECT 1 FROM log_batches WHERE run_id=$1 AND batch_seq=$2::BIGINT"
        " AND first_time_us=$3::BIGINT",
        run_id.c_str(), batch_seq, first_time_us).empty();
}

void LogRepository::add_batch(const std::string& run_id, int64_t batch_seq,
                              int64_t first_time_us) {
    db::get_db_client()->execSqlSync(
        "INSERT INTO log_batches (run_id, batch_seq, first_time_us)"
        " VALUES ($1, $2::BIGINT, $3::BIGINT) ON CONFLICT DO NOTHING",
        run_id.c_str(), batch_seq, first_time_us);
}

}  // namespace zion
