#pragma once
// orchestration/Scheduler.h — starts scheduled runs when they are due.
#include "orchestration/BoardService.h"
#include "services/RunService.h"
#include "services/ScheduleService.h"
#include "services/TemplateService.h"

#include <condition_variable>
#include <mutex>
#include <thread>

namespace zion::orchestration {

class Scheduler {
public:
    Scheduler(ScheduleService& schedules, TemplateService& templates, RunService& runs,
              BoardService& board);
    ~Scheduler();

    void start();
    void stop();

    // Starts every run that is due now. Each schedule fires once, however long
    // it was due; one that cannot start leaves a failed run saying why.
    void run_due();

private:
    void loop();
    void fire(const Schedule& schedule);

    ScheduleService& schedules_;
    TemplateService& templates_;
    RunService&      runs_;
    BoardService&    board_;

    std::mutex              mutex_;
    std::condition_variable wake_;
    bool                    running_ = false;
    std::thread             thread_;
};

}  // namespace zion::orchestration
