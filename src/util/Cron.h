#pragma once
// util/Cron.h — five-field cron expressions, in UTC:
//   minute hour day-of-month month day-of-week (0 or 7 is Sunday)
// Each field takes *, numbers, ranges (1-5), steps (*/15, 8-18/2) and lists.
// As in cron, when both day fields are restricted either one is enough.

#include <ctime>
#include <optional>
#include <string>

namespace zion::util {

// The first matching minute after the given time. Empty if the expression is
// not valid or never matches.
std::optional<std::time_t> cron_next(const std::string& expression, std::time_t after);

}  // namespace zion::util
