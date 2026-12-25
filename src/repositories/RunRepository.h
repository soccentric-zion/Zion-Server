#pragma once
// repositories/RunRepository.h
#include <optional>
#include <string>
#include <vector>

namespace zion {

struct Run {
    std::string id;
    std::string name;
    std::string description;
    std::string test_config_snapshot_json;
    std::string mode;
    std::string status;
    std::string started_at;
    std::string ended_at;
    std::string error_message;
    std::string tags_json;
    std::string notes;
    bool        baseline_flag = false;
    std::string attached_files_json;
    std::string created_at;
    std::string created_by;
};

struct RunFilter {
    std::string status;
    std::string mode;
    std::string tag;
    std::string from_ts;
    std::string to_ts;
    std::string search;
    int limit  = 50;
    int offset = 0;
};

class RunRepository {
public:
    Run create(const Run& r);
    std::optional<Run> find_by_id(const std::string& id);
    std::vector<Run>   list(const RunFilter& f);
    void update_status(const std::string& id, const std::string& status,
                       const std::string& error_message = "");
    void set_started(const std::string& id);
    // Ends a run that is still queued, running or paused; false if it was not.
    bool set_ended(const std::string& id, const std::string& status,
                   const std::string& error_message = "");
    void add_module(const std::string& run_id, const std::string& module_id);
    // False if the run has no such unfinished module.
    bool finish_module(const std::string& run_id, const std::string& module_id);
    std::vector<std::string> unfinished_modules(const std::string& run_id);
    bool has_modules(const std::string& run_id);
    // Finished runs, baselines left out, that ended more than days ago.
    std::vector<std::string> expired(int days);
    // Of the same kind of run, removes the oldest results (with their subtests)
    // beyond keep; returns {run id, results removed}.
    std::vector<std::pair<std::string, int>> trim_results(int keep);
    // Any result with status FAIL, ERROR or TIMEOUT.
    bool has_failed_results(const std::string& run_id);
    void update_notes(const std::string& id, const std::string& notes);
    void update_tags(const std::string& id, const std::string& tags_json);
    void set_baseline(const std::string& id, const std::string& mode);
    void remove(const std::string& id);
};

}  // namespace zion
