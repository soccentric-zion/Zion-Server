#include "util/Time.h"

#include <chrono>
#include <regex>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace zion::util {

std::string utc_now_iso8601() {
    return to_iso8601(Clock::now());
}

int64_t utc_now_us() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        Clock::now().time_since_epoch()).count();
}

std::string to_iso8601(TimePoint tp) {
    auto t = Clock::to_time_t(tp);
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(tp.time_since_epoch()).count() % 1000000;
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tm);
    char out[48];
    std::snprintf(out, sizeof(out), "%s.%06lldZ", buf, static_cast<long long>(us));
    return out;
}

TimePoint parse_iso8601(const std::string& s) {
    std::tm tm{};
    std::istringstream ss{s};
    ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    if (ss.fail()) return Clock::from_time_t(0);
    return Clock::from_time_t(std::mktime(&tm));
}

bool is_time(const std::string& s) {
    static const std::regex kTime{
        R"((\d{4})-(\d\d)-(\d\d)([T ](\d\d):(\d\d)(:(\d\d)(\.\d+)?)?(Z|[+-](0\d|1[0-4])(:?[0-5]\d)?)?)?)"};
    std::smatch m;
    if (!std::regex_match(s, m, kTime)) return false;
    const auto n = [&m](int i) { return m[i].matched ? std::stoi(m[i].str()) : 0; };
    const std::chrono::year_month_day date{std::chrono::year{n(1)},
                                           std::chrono::month(n(2)),
                                           std::chrono::day(n(3))};
    return n(1) > 0 && date.ok() && n(5) < 24 && n(6) < 60 && n(8) < 60;
}

}  // namespace zion::util
