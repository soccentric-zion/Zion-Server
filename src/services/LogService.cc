#include "services/LogService.h"

#include "orchestration/BoardService.h"

namespace zion {

LogEntry LogService::ingest(const LogEntry& e) {
    auto saved = log_repo_.insert(e);
    broadcast(saved);
    return saved;
}

namespace {

// The database takes these names only.
std::string severity_of(const std::string& level) {
    for (const char* known : {"trace", "debug", "info", "warn", "error", "critical"}) {
        if (level == known) return level;
    }
    if (level == "warning") return "warn";
    if (level == "fatal") return "critical";
    return "info";
}

}  // namespace

void LogService::ingest_board_batch(const acadia::stream::LogBatch& batch) {
    if (batch.lines().empty()) return;
    const auto& first = batch.lines(0).timestamp();
    const int64_t first_us = first.seconds() * 1'000'000 + first.nanos() / 1000;
    // Sent again because the acknowledgement got lost.
    if (log_repo_.has_batch(batch.run_id(), batch.batch_seq(), first_us)) return;
    for (const auto& line : batch.lines()) {
        LogEntry e;
        // Empty for "_system": the line belongs to no run.
        e.run_id   = orchestration::run_id_of(
            line.run_id().empty() ? batch.run_id() : line.run_id());
        e.source   = line.source().empty() ? "journald" : line.source();
        e.severity = severity_of(line.level());
        e.message  = line.text();
        e.time_us  = line.timestamp().seconds() * 1'000'000 + line.timestamp().nanos() / 1000;
        ingest(e);
    }
    // Only now: a batch that failed part way is stored when it comes again.
    log_repo_.add_batch(batch.run_id(), batch.batch_seq(), first_us);
}

std::vector<LogEntry> LogService::list(const LogFilter& f) {
    return log_repo_.list(f);
}

uint64_t LogService::subscribe(LogSubscriber cb) {
    std::lock_guard<std::mutex> lock{subs_mutex_};
    uint64_t id = next_sub_id_++;
    subs_[id] = std::move(cb);
    return id;
}

void LogService::unsubscribe(uint64_t sub_id) {
    std::lock_guard<std::mutex> lock{subs_mutex_};
    subs_.erase(sub_id);
}

void LogService::broadcast(const LogEntry& e) {
    std::lock_guard<std::mutex> lock{subs_mutex_};
    for (auto& [id, cb] : subs_) {
        try { cb(e); } catch (...) {}
    }
}

LogBookmark LogService::create_bookmark(const std::string& user_id,
                                         const std::string& log_id,
                                         const std::string& note) {
    return log_repo_.create_bookmark(user_id, log_id, note);
}

std::vector<LogBookmark> LogService::list_bookmarks(const std::string& user_id) {
    return log_repo_.list_bookmarks(user_id);
}

void LogService::remove_bookmark(const std::string& id, const std::string& user_id) {
    log_repo_.remove_bookmark(id, user_id);
}

SavedLogView LogService::create_view(const std::string& user_id,
                                      const std::string& name,
                                      const std::string& filters_json) {
    return log_repo_.create_view(user_id, name, filters_json);
}

std::vector<SavedLogView> LogService::list_views(const std::string& user_id) {
    return log_repo_.list_views(user_id);
}

}  // namespace zion
