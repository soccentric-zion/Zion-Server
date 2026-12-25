#include "repositories/SettingsRepository.h"

#include "db/DbClient.h"

#include <drogon/orm/DbClient.h>

namespace zion {

int SettingsRepository::get_int(const std::string& key, int fallback) {
    auto rows = db::get_db_client()->execSqlSync(
        "SELECT value FROM app_settings WHERE key=$1", key.c_str());
    return rows.empty() ? fallback : std::stoi(rows[0]["value"].as<std::string>());
}

void SettingsRepository::set_int(const std::string& key, int value) {
    const std::string text = std::to_string(value);
    db::get_db_client()->execSqlSync(
        "INSERT INTO app_settings (key, value, updated_at) VALUES ($1,$2,NOW()) "
        "ON CONFLICT (key) DO UPDATE SET value=$2, updated_at=NOW()",
        key.c_str(), text.c_str());
}

}  // namespace zion
