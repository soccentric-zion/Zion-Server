#pragma once
// orchestration/RetentionScheduler.h — background thread that applies the
// saved retention settings. Baselines and unfinished runs are never touched.

#include "repositories/SettingsRepository.h"
#include "services/RunService.h"

#include <atomic>
#include <chrono>
#include <thread>

namespace zion {

class RetentionScheduler {
public:
    explicit RetentionScheduler(RunService& run_svc,
                                std::chrono::seconds interval = std::chrono::hours(24));

    ~RetentionScheduler();

    void start();
    void stop();

    // Deletes runs that ended more than retention_days ago, then the oldest
    // results of runs holding more than max_run_results. 0 turns either off.
    void sweep();

private:
    void run_loop();

    RunService&          run_svc_;
    SettingsRepository   settings_;
    std::chrono::seconds interval_;
    std::atomic<bool>    running_{false};
    std::thread          thread_;
};

}  // namespace zion
