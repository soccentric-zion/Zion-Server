#pragma once
// repositories/SettingsRepository.h — the app_settings table.

#include <string>

namespace zion {

class SettingsRepository {
public:
    // The number stored under key, or fallback if there is none.
    int  get_int(const std::string& key, int fallback);
    void set_int(const std::string& key, int value);
};

}  // namespace zion
