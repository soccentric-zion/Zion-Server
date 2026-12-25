#include "orchestration/RetentionScheduler.h"

#include <spdlog/spdlog.h>

#include <chrono>

namespace zion {

RetentionScheduler::RetentionScheduler(RunService& run_svc, std::chrono::seconds interval)
    : run_svc_(run_svc), interval_(interval) {}

RetentionScheduler::~RetentionScheduler() {
    stop();
}

void RetentionScheduler::start() {
    if (running_.exchange(true)) return;  // already running
    thread_ = std::thread(&RetentionScheduler::run_loop, this);
    spdlog::info("RetentionScheduler started");
}

void RetentionScheduler::stop() {
    if (!running_.exchange(false)) return;
    if (thread_.joinable()) thread_.join();
}

void RetentionScheduler::run_loop() {
    // Do an immediate sweep on startup, then repeat at interval_.
    while (running_.load()) {
        try {
            sweep();
        } catch (const std::exception& e) {
            spdlog::error("RetentionScheduler: {}", e.what());
        }
        // Sleep in short bursts so we can respond to stop() promptly.
        auto deadline = std::chrono::steady_clock::now() + interval_;
        while (running_.load() && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::seconds(5));
        }
    }
}

void RetentionScheduler::sweep() {
    // The defaults are those the migration stores.
    const int days = settings_.get_int("retention_days", 90);
    const int max_results = settings_.get_int("max_run_results", 0);

    if (days > 0) {
        int deleted = 0;
        for (const auto& id : run_svc_.expired_runs(days)) {
            try {
                run_svc_.delete_run(id, "");  // no user
                ++deleted;
            } catch (const std::exception& ex) {
                spdlog::warn("RetentionScheduler: failed to delete run {}: {}", id, ex.what());
            }
        }
        if (deleted > 0) {
            spdlog::info("RetentionScheduler: deleted {} run(s) older than {} days", deleted, days);
        }
    }

    if (max_results > 0) {
        for (const auto& [id, count] : run_svc_.trim_results(max_results)) {
            spdlog::info("RetentionScheduler: removed {} old result(s) of run {}", count, id);
        }
    }
}

}  // namespace zion
