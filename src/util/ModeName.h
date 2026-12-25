#pragma once
// util/ModeName.h — the name of each execution mode, used in the database and
// the REST API. The number is HAL's hal.common.ExecutionMode.

#include <array>
#include <string>

namespace zion::util {

inline constexpr std::array<const char*, 4> kModeNames{
    "single_shot", "long_run", "monitoring", "event"};

// 0 (EXECUTION_MODE_UNSPECIFIED) if the name is unknown.
inline int mode_number(const std::string& name) {
    for (std::size_t i = 0; i < kModeNames.size(); ++i) {
        if (name == kModeNames[i]) return static_cast<int>(i) + 1;
    }
    return 0;
}

// Empty if the number is not an execution mode.
inline std::string mode_name(int number) {
    if (number < 1 || number > static_cast<int>(kModeNames.size())) return "";
    return kModeNames[static_cast<std::size_t>(number - 1)];
}

}  // namespace zion::util
