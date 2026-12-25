#include "util/Cron.h"
#include <gtest/gtest.h>

namespace {
std::string next(const std::string& expression, const char* after) {
    std::tm tm{};
    strptime(after, "%Y-%m-%d %H:%M", &tm);
    const auto t = zion::util::cron_next(expression, timegm(&tm));
    if (!t) return "never";
    char out[32];
    std::strftime(out, sizeof(out), "%Y-%m-%d %H:%M", gmtime_r(&*t, &tm));
    return out;
}
}  // namespace

TEST(CronTest, NextTime) {
    EXPECT_EQ(next("* * * * *", "2026-01-01 10:00"), "2026-01-01 10:01");
    EXPECT_EQ(next("*/15 * * * *", "2026-01-01 10:16"), "2026-01-01 10:30");
    EXPECT_EQ(next("0 */6 * * *", "2026-01-01 19:00"), "2026-01-02 00:00");
    EXPECT_EQ(next("30 2 * * *", "2026-01-01 02:30"), "2026-01-02 02:30");
    EXPECT_EQ(next("0 8-18/2 * * 1-5", "2026-01-02 18:00"), "2026-01-05 08:00");  // Fri -> Mon
    EXPECT_EQ(next("0 0 * * 7", "2026-01-01 00:00"), "2026-01-04 00:00");         // Sunday
    EXPECT_EQ(next("0 0 1,15 * *", "2026-01-02 00:00"), "2026-01-15 00:00");
    EXPECT_EQ(next("0 0 13 * 5", "2026-01-03 00:00"), "2026-01-09 00:00");        // either day
    EXPECT_EQ(next("0 0 29 2 *", "2026-01-01 00:00"), "2028-02-29 00:00");
}

TEST(CronTest, Rejected) {
    for (const char* bad : {"", "* * * *", "60 * * * *", "* 24 * * *", "* * 0 * *",
                            "* * * 13 *", "*/0 * * * *", "5-1 * * * *", "1, * * * *",
                            "@daily", "0 0 30 2 *"}) {
        EXPECT_EQ(next(bad, "2026-01-01 00:00"), "never") << bad;
    }
}
