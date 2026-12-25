#include "services/ScheduleService.h"
#include "util/Cron.h"
#include "util/Errors.h"
#include "util/Time.h"
#include "util/Uuid.h"

#include <chrono>
#include <sstream>

namespace zion {
namespace {
void check_run_at(const std::string& run_at) {
    if (!util::is_time(run_at)) throw ValidationError("run_at is not a time");
}
}  // namespace

Schedule ScheduleService::create(const Schedule& s, const std::string& actor_user_id) {
    Schedule copy = s;
    copy.created_by = actor_user_id;
    if (copy.cron_expression.empty() == copy.run_at.empty()) {
        throw ValidationError("give either cron_expression or run_at");
    }
    if (!util::is_valid_uuid(copy.template_id) || !templates_.find_by_id(copy.template_id)) {
        throw ValidationError("template_id names no template");
    }
    if (!copy.run_at.empty()) {
        check_run_at(copy.run_at);
        copy.next_run_at = copy.run_at;  // one-time
    }
    if (!copy.cron_expression.empty() && copy.next_run_at.empty()) {
        copy.next_run_at = compute_next_run(copy.cron_expression);
    }
    auto created = repo_.create(copy);
    audit_repo_.log(actor_user_id, "schedule.created", "schedule", created.id, "{}");
    return created;
}

Schedule ScheduleService::get(const std::string& id) {
    auto opt = repo_.find_by_id(id);
    if (!opt) throw NotFoundError("schedule " + id);
    return *opt;
}

std::vector<Schedule> ScheduleService::list_enabled() {
    return repo_.list_enabled();
}

Schedule ScheduleService::update(const Schedule& s, const std::string& actor_user_id) {
    Schedule copy = s;
    const Schedule before = get(s.id);
    if (copy.cron_expression.empty() == copy.run_at.empty()) {
        throw ValidationError("give either cron_expression or run_at");
    }
    if (copy.cron_expression != before.cron_expression) {
        copy.next_run_at = copy.cron_expression.empty() ? "" : compute_next_run(copy.cron_expression);
    }
    if (copy.run_at != before.run_at) {
        if (!copy.run_at.empty()) check_run_at(copy.run_at);
        copy.next_run_at = copy.run_at;
    }
    repo_.update(copy);
    audit_repo_.log(actor_user_id, "schedule.updated", "schedule", s.id, "{}");
    return get(s.id);
}

void ScheduleService::set_enabled(const std::string& id, bool enabled,
                                   const std::string& actor_user_id) {
    // Times missed while it was off are not made up.
    if (Schedule s = get(id); enabled && !s.enabled && !s.cron_expression.empty()) {
        s.next_run_at = compute_next_run(s.cron_expression);
        s.enabled = true;
        repo_.update(s);
    }
    repo_.set_enabled(id, enabled);
    audit_repo_.log(actor_user_id,
                    enabled ? "schedule.enabled" : "schedule.disabled",
                    "schedule", id, "{}");
}

void ScheduleService::remove(const std::string& id, const std::string& actor_user_id) {
    repo_.remove(id);
    audit_repo_.log(actor_user_id, "schedule.deleted", "schedule", id, "{}");
}

std::vector<Schedule> ScheduleService::get_due_schedules() {
    return repo_.list_due(util::utc_now_iso8601());
}

void ScheduleService::record_fired(const Schedule& s) {
    repo_.record_run(s.id, s.cron_expression.empty() ? ""
                                                     : compute_next_run(s.cron_expression));
}

std::string ScheduleService::compute_next_run(const std::string& cron_expr) {
    const auto next = util::cron_next(cron_expr, std::time(nullptr));
    if (!next) {
        throw ValidationError("'" + cron_expr + "' is not a cron expression with a next time");
    }
    return util::to_iso8601(std::chrono::system_clock::from_time_t(*next));
}

}  // namespace zion
