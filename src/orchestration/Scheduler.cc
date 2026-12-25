#include "orchestration/Scheduler.h"

#include "orchestration/RunSpec.h"

#include <spdlog/spdlog.h>

#include <chrono>

namespace zion::orchestration {

Scheduler::Scheduler(ScheduleService& schedules, TemplateService& templates,
                     RunService& runs, BoardService& board)
    : schedules_(schedules), templates_(templates), runs_(runs), board_(board) {}

Scheduler::~Scheduler() { stop(); }

void Scheduler::start() {
    running_ = true;
    thread_ = std::thread([this] { loop(); });
    spdlog::info("Scheduler started");
}

void Scheduler::stop() {
    {
        std::lock_guard lock{mutex_};
        running_ = false;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void Scheduler::loop() {
    std::unique_lock lock{mutex_};
    while (running_) {
        lock.unlock();
        try {
            run_due();
        } catch (const std::exception& e) {
            spdlog::error("Scheduler: {}", e.what());
        }
        lock.lock();
        wake_.wait_for(lock, std::chrono::seconds{5}, [this] { return !running_; });
    }
}

void Scheduler::run_due() {
    for (const auto& schedule : schedules_.get_due_schedules()) {
        // Moved on first: whatever happens next, it does not fire again for
        // this time.
        schedules_.record_fired(schedule);
        try {
            fire(schedule);
        } catch (const std::exception& e) {
            spdlog::error("Scheduler: schedule id={}: {}", schedule.id, e.what());
        }
    }
}

void Scheduler::fire(const Schedule& schedule) {
    const Template source = templates_.get(schedule.template_id);
    const std::string mode = source.mode.empty() ? "single_shot" : source.mode;
    const std::string name = "Scheduled: " + source.name;
    spdlog::info("Scheduler: schedule id={} is due", schedule.id);
    try {
        TestConfig config;
        config.common_config_json =
            source.common_config_json.empty() ? "{}" : source.common_config_json;
        config.modules_json = source.modules_json.empty() ? "[]" : source.modules_json;
        board_.start_run(build_run_spec(config, mode, board_.registry()), name,
                         schedule.created_by);
    } catch (const std::exception& e) {
        const Run run = runs_.start_run("{}", mode, name, schedule.created_by);
        runs_.complete_run(run.id, "failed", e.what());
    }
}

}  // namespace zion::orchestration
