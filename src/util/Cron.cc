#include "util/Cron.h"

#include <array>
#include <bitset>
#include <sstream>
#include <vector>

namespace zion::util {

namespace {

using Field = std::bitset<60>;

bool number(const std::string& text, int& out) {
    if (text.empty() || text.size() > 2 ||
        text.find_first_not_of("0123456789") != std::string::npos) {
        return false;
    }
    out = std::stoi(text);
    return true;
}

bool parse_part(std::string part, int low, int high, Field& out) {
    int step = 1;
    if (const auto slash = part.find('/'); slash != std::string::npos) {
        if (!number(part.substr(slash + 1), step) || step == 0) return false;
        part.resize(slash);
    }
    int first = low;
    int last = high;
    if (part != "*") {
        const auto dash = part.find('-');
        if (!number(part.substr(0, dash), first)) return false;
        last = first;
        if (dash != std::string::npos && !number(part.substr(dash + 1), last)) return false;
        if (first < low || last > high || first > last) return false;
    }
    for (int v = first; v <= last; v += step) out.set(static_cast<std::size_t>(v));
    return true;
}

bool parse_field(const std::string& text, int low, int high, Field& out) {
    std::istringstream parts{text};
    std::string part;
    while (std::getline(parts, part, ',')) {
        if (!parse_part(part, low, high, out)) return false;
    }
    return out.any() && text.back() != ',';
}

}  // namespace

std::optional<std::time_t> cron_next(const std::string& expression, std::time_t after) {
    std::istringstream in{expression};
    std::vector<std::string> text;
    for (std::string word; in >> word;) text.push_back(word);
    if (text.size() != 5) return std::nullopt;

    constexpr std::array<std::array<int, 2>, 5> kRange{
        {{0, 59}, {0, 23}, {1, 31}, {1, 12}, {0, 7}}};
    std::array<Field, 5> field;
    for (std::size_t i = 0; i < field.size(); ++i) {
        if (!parse_field(text[i], kRange[i][0], kRange[i][1], field[i])) return std::nullopt;
    }
    auto& [minute, hour, day, month, weekday] = field;
    if (weekday[7]) weekday.set(0);
    const bool any_day = text[2][0] == '*';
    const bool any_weekday = text[4][0] == '*';

    std::time_t t = after - after % 60 + 60;
    // Long enough for 29 February.
    const std::time_t end = after + std::time_t{5} * 366 * 86400;
    while (t < end) {
        std::tm when{};
        gmtime_r(&t, &when);
        const bool by_day = day[static_cast<std::size_t>(when.tm_mday)];
        const bool by_weekday = weekday[static_cast<std::size_t>(when.tm_wday)];
        const bool day_ok = any_day || any_weekday ? by_day && by_weekday
                                                   : by_day || by_weekday;
        if (!month[static_cast<std::size_t>(when.tm_mon + 1)] || !day_ok) {
            t += 86400 - t % 86400;  // the next day
        } else if (!hour[static_cast<std::size_t>(when.tm_hour)]) {
            t += 3600 - t % 3600;
        } else if (!minute[static_cast<std::size_t>(when.tm_min)]) {
            t += 60;
        } else {
            return t;
        }
    }
    return std::nullopt;
}

}  // namespace zion::util
