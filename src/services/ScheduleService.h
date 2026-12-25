#pragma once
// services/ScheduleService.h
#include "repositories/ScheduleRepository.h"
#include "repositories/TemplateRepository.h"
#include "repositories/AuditRepository.h"
#include <optional>
#include <string>
#include <vector>

namespace zion {

class ScheduleService {
public:
    Schedule create(const Schedule& s, const std::string& actor_user_id);
    Schedule get(const std::string& id);
    std::vector<Schedule> list_enabled();
    Schedule update(const Schedule& s, const std::string& actor_user_id);
    void set_enabled(const std::string& id, bool enabled, const std::string& actor_user_id);
    void remove(const std::string& id, const std::string& actor_user_id);

    // Returns schedules that are due to fire (next_run_at <= now).
    std::vector<Schedule> get_due_schedules();

    // Records that a schedule was triggered and sets its next time; a one-time
    // schedule has none.
    void record_fired(const Schedule& s);

private:
    ScheduleRepository repo_;
    AuditRepository    audit_repo_;
    TemplateRepository templates_;

    // The next time of a cron expression. Throws ValidationError.
    static std::string compute_next_run(const std::string& cron_expr);
};

}  // namespace zion
