#include "services/RunService.h"
#include "util/Errors.h"
#include "util/ResultConvert.h"

#include <json/json.h>
#include <spdlog/spdlog.h>

#include <mutex>
#include <stdexcept>

namespace zion {

Run RunService::start_run(const std::string& config_snapshot_json,
                           const std::string& mode,
                           const std::string& name,
                           const std::string& actor_user_id) {
    Run r;
    r.name                      = name.empty() ? "Run" : name;
    r.test_config_snapshot_json = config_snapshot_json;
    r.mode                      = mode;
    r.status                    = "queued";
    r.created_by                = actor_user_id;
    auto created = run_repo_.create(r);
    audit_repo_.log(actor_user_id, "run.created", "run", created.id, "{}");
    spdlog::info("run: created id={} mode={}", created.id, mode);
    return created;
}

Run RunService::get_run(const std::string& id) {
    auto opt = run_repo_.find_by_id(id);
    if (!opt) throw NotFoundError("run " + id);
    return *opt;
}

std::vector<Run> RunService::list_runs(const RunFilter& f) {
    return run_repo_.list(f);
}

void RunService::mark_running(const std::string& run_id) {
    run_repo_.set_started(run_id);
    audit_repo_.log("", "run.started", "run", run_id, "{}");
    broadcast_status(run_id);
    spdlog::info("run: started id={}", run_id);
}

namespace {

Result to_row(const hal::common::TestResult& tr, const std::string& run_id,
              const std::string& module_version, const std::string& mode) {
    Result r = util::proto_to_result(tr, run_id, module_version, mode);
    // Keep the message itself too; the columns do not hold every field.
    const std::string bytes = tr.SerializeAsString();
    r.payload_bytes.assign(bytes.begin(), bytes.end());
    r.payload_type_url = "type.googleapis.com/hal.common.TestResult";
    return r;
}

}  // namespace

bool RunService::ingest_batch(const std::string& run_id, const std::string& module_id,
                              int64_t batch_seq, const std::string& mode,
                              const std::vector<hal::common::TestResult>& results) {
    std::vector<Result> rows;
    for (const auto& tr : results) rows.push_back(to_row(tr, run_id, "", mode));
    const auto saved = result_repo_.insert_batch(run_id, module_id, batch_seq, rows);
    if (!saved) return false;
    for (const auto& r : *saved) {
        broadcast_result(run_id, r);
        try {
            alerts_.check(r);
            thresholds_.evaluate(r);
            notify(r);
        } catch (const std::exception& e) {
            // The result is stored; a notification must not keep the board resending it.
            spdlog::error("run: notifying failed run_id={}: {}", run_id, e.what());
        }
    }
    return true;
}

void RunService::notify(const Result& result) {
    const bool failure = is_terminal_failure(result.status, result.severity);
    if (!failure && !is_warning(result.status, result.severity)) return;
    const char* kind = failure ? "test.failure" : "test.warning";
    Json::Value payload;
    payload["run_id"]    = result.run_id;
    payload["module_id"] = result.module_id;
    payload["test_id"]   = result.test_id;
    // Once per test and run, however often it fails.
    if (notif_repo_.raised(kind, Json::FastWriter{}.write(payload))) return;
    payload["status"]    = std::to_string(result.status);
    payload["severity"]  = std::to_string(result.severity);
    payload["result_id"] = result.id;
    notifier_.emit(kind, Json::FastWriter{}.write(payload));
}

// static
bool RunService::is_terminal_failure(int16_t status, int16_t severity) {
    // FAIL=2, ERROR=3, TIMEOUT=4 with ERROR=3 or CRITICAL=4 severity.
    bool bad_status   = (status == 2 || status == 3 || status == 4);
    bool bad_severity = (severity == 3 || severity == 4);
    return bad_status && bad_severity;
}

// static
bool RunService::is_warning(int16_t status, int16_t severity) {
    // FAIL=2 or ERROR=3 with WARNING=2 severity.
    bool bad_status = (status == 2 || status == 3);
    return bad_status && (severity == 2);
}

// static
std::string RunService::module_badge(const RunModuleSummary& s,
                                      bool module_enabled_in_run) {
    if (!module_enabled_in_run || s.result_count == 0)
        return "NEVER";

    switch (s.last_status) {
    case 1: return "PASS";       // TEST_STATUS_PASS
    case 2: return "FAIL";       // TEST_STATUS_FAIL
    case 3: return "FAIL";       // TEST_STATUS_ERROR → treat as FAIL badge
    case 4: return "FAIL";       // TEST_STATUS_TIMEOUT → treat as FAIL badge
    case 5: return "ABORTED";    // TEST_STATUS_ABORTED
    case 7: return "NEVER";      // TEST_STATUS_SKIPPED → counts as no result
    default: return "NEVER";
    }
}

void RunService::complete_run(const std::string& run_id, const std::string& status,
                               const std::string& error) {
    if (!run_repo_.set_ended(run_id, status, error)) return;  // already over
    Json::Value detail{Json::objectValue};
    if (!error.empty()) detail["error"] = error;  // may hold quotes
    audit_repo_.log("", "run." + status, "run", run_id, Json::FastWriter{}.write(detail));
    spdlog::info("run: {} id={}", status, run_id);
    broadcast_status(run_id);

    if (status == "completed" || status == "failed") {
        std::string kind = (status == "failed") ? "run.failed" : "run.completed";
        Json::Value payload;
        payload["run_id"] = run_id;
        payload["status"] = status;
        notif_repo_.create(kind, Json::FastWriter{}.write(payload));
    } else if (status == "cancelled") {
        Json::Value payload;
        payload["run_id"] = run_id;
        notif_repo_.create("run.aborted", Json::FastWriter{}.write(payload));
        audit_repo_.log("", "run.aborted_with_partial_results", "run", run_id, "{}");
    }
}

void RunService::add_module(const std::string& run_id, const std::string& module_id) {
    run_repo_.add_module(run_id, module_id);
}

void RunService::finish_module(const std::string& run_id, const std::string& module_id) {
    if (!run_repo_.finish_module(run_id, module_id)) return;
    if (!run_repo_.unfinished_modules(run_id).empty()) return;
    if (run_repo_.has_failed_results(run_id)) {
        complete_run(run_id, "failed", "some tests did not pass");
    } else {
        complete_run(run_id, "completed");
    }
}

std::vector<std::string> RunService::unfinished_modules(const std::string& run_id) {
    return run_repo_.unfinished_modules(run_id);
}

void RunService::cancel_run(const std::string& run_id, const std::string& actor_user_id) {
    complete_run(run_id, "cancelled");
    audit_repo_.log(actor_user_id, "run.cancelled", "run", run_id, "{}");
}

void RunService::pause_run(const std::string& run_id, const std::string& actor_user_id) {
    run_repo_.update_status(run_id, "paused");
    broadcast_status(run_id);
    audit_repo_.log(actor_user_id, "run.paused", "run", run_id, "{}");
}

void RunService::resume_run(const std::string& run_id, const std::string& actor_user_id) {
    run_repo_.update_status(run_id, "running");
    broadcast_status(run_id);
    audit_repo_.log(actor_user_id, "run.resumed", "run", run_id, "{}");
}

uint64_t RunService::subscribe_results(const std::string& run_id,
                                        ResultSubscriber cb,
                                        StatusSubscriber on_status) {
    std::lock_guard<std::mutex> lock{subs_mutex_};
    uint64_t id = next_sub_id_++;
    subs_[id] = std::move(cb);
    if (on_status) status_subs_[id] = std::move(on_status);
    run_subs_[run_id].push_back(id);
    return id;
}

void RunService::unsubscribe_results(uint64_t sub_id) {
    std::lock_guard<std::mutex> lock{subs_mutex_};
    subs_.erase(sub_id);
    status_subs_.erase(sub_id);
    for (auto& [rid, ids] : run_subs_) {
        ids.erase(std::remove(ids.begin(), ids.end(), sub_id), ids.end());
    }
}

void RunService::broadcast_status(const std::string& run_id) {
    std::lock_guard<std::mutex> lock{subs_mutex_};
    auto it = run_subs_.find(run_id);
    if (it == run_subs_.end() || it->second.empty()) return;
    const auto run = run_repo_.find_by_id(run_id);
    if (!run) return;
    for (uint64_t sub_id : it->second) {
        auto sit = status_subs_.find(sub_id);
        if (sit != status_subs_.end()) {
            try { sit->second(*run); } catch (...) {}
        }
    }
}

void RunService::broadcast_result(const std::string& run_id, const Result& r) {
    std::lock_guard<std::mutex> lock{subs_mutex_};
    auto it = run_subs_.find(run_id);
    if (it == run_subs_.end()) return;
    for (uint64_t sub_id : it->second) {
        auto sit = subs_.find(sub_id);
        if (sit != subs_.end()) {
            try { sit->second(r); } catch (...) {}
        }
    }
}

int64_t RunService::count_results(const std::string& run_id) {
    return result_repo_.count_for_run(run_id);
}

std::vector<Result> RunService::get_results(const ResultFilter& f) {
    return result_repo_.list(f);
}

std::optional<Result> RunService::get_result(const std::string& id) {
    return result_repo_.find_by_id(id);
}

std::vector<RunModuleSummary> RunService::get_module_summaries(const std::string& run_id) {
    return result_repo_.find_last_per_module(run_id);
}

std::vector<TrendPoint> RunService::get_module_trend(const std::string& module_id,
                                                      const std::string& test_id,
                                                      const std::string& field,
                                                      const std::string& from_ts,
                                                      const std::string& to_ts) {
    return result_repo_.find_module_trend(module_id, test_id, field, from_ts, to_ts);
}

std::vector<double> RunService::get_distribution(const std::string& module_id,
                                                   const std::string& test_id,
                                                   const std::string& field,
                                                   const std::vector<std::string>& run_ids) {
    return result_repo_.find_distribution(module_id, test_id, field, run_ids);
}

std::vector<CompareEntry> RunService::get_compare(const std::string& run_a,
                                                   const std::string& run_b) {
    return result_repo_.find_for_compare(run_a, run_b);
}

std::vector<Result> RunService::get_subtests(const std::string& parent_id) {
    return result_repo_.get_subtests(parent_id);
}

void RunService::set_baseline(const std::string& run_id,
                               const std::string& actor_user_id) {
    auto run = get_run(run_id);
    run_repo_.set_baseline(run_id, run.mode);
    audit_repo_.log(actor_user_id, "run.baseline_set", "run", run_id, "{}");
}

void RunService::delete_run(const std::string& run_id,
                             const std::string& actor_user_id) {
    run_repo_.remove(run_id);
    audit_repo_.log(actor_user_id, "run.deleted", "run", run_id, "{}");
}

std::vector<std::string> RunService::expired_runs(int days) {
    return run_repo_.expired(days);
}

std::vector<std::pair<std::string, int>> RunService::trim_results(int max_results) {
    auto trimmed = run_repo_.trim_results(max_results);
    for (const auto& [run_id, removed] : trimmed) {
        Json::Value detail;
        detail["removed"] = removed;
        audit_repo_.log("", "run.results_removed", "run", run_id,
                        Json::FastWriter{}.write(detail));
    }
    return trimmed;
}

int RunService::reconcile_stale_runs() {
    int count = 0;
    for (const char* status : {"queued", "running", "paused"}) {
        RunFilter f;
        f.status = status;
        f.limit = 1000;
        for (const auto& r : run_repo_.list(f)) {
            const bool sent = r.status != "queued" && run_repo_.has_modules(r.id);
            if (sent && !run_repo_.unfinished_modules(r.id).empty()) continue;
            if (!sent) {
                complete_run(r.id, "failed", "Server restarted before the run was sent");
            } else if (run_repo_.has_failed_results(r.id)) {
                complete_run(r.id, "failed", "some tests did not pass");
            } else {
                complete_run(r.id, "completed");
            }
            ++count;
        }
    }
    return count;
}

}  // namespace zion
