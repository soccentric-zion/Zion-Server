#include "repositories/AlertRepository.h"

#include "db/DbClient.h"
#include "db/Query.h"

#include <drogon/orm/DbClient.h>

namespace zion {

namespace {

const std::string kColumns =
    "id, module_id, field_path, operator, threshold, severity, enabled,"
    " created_at::TEXT, created_by::TEXT";

AlertRule to_rule(const drogon::orm::Row& r) {
    AlertRule rule;
    rule.id         = r["id"].as<std::string>();
    rule.module_id  = r["module_id"].as<std::string>();
    rule.field_path = r["field_path"].as<std::string>();
    rule.op         = r["operator"].as<std::string>();
    rule.threshold  = r["threshold"].as<double>();
    rule.severity   = r["severity"].as<std::string>();
    rule.enabled    = r["enabled"].as<bool>();
    rule.created_at = r["created_at"].as<std::string>();
    rule.created_by = r["created_by"].isNull() ? "" : r["created_by"].as<std::string>();
    return rule;
}

std::vector<AlertRule> to_rules(const drogon::orm::Result& rows) {
    std::vector<AlertRule> out;
    for (const auto& r : rows) out.push_back(to_rule(r));
    return out;
}

}  // namespace

// The threshold goes as text: it is exact, and FLOAT reads it back.
AlertRule AlertRepository::create(const AlertRule& rule) {
    auto rows = db::get_db_client()->execSqlSync(
        "INSERT INTO alert_rules"
        " (module_id, field_path, operator, threshold, severity, enabled, created_by)"
        " VALUES ($1, $2, $3, $4::FLOAT8, $5, $6, $7::UUID) RETURNING " + kColumns,
        rule.module_id.c_str(), rule.field_path.c_str(), rule.op.c_str(),
        std::to_string(rule.threshold), rule.severity.c_str(), rule.enabled,
        db::or_null(rule.created_by));
    return to_rule(rows[0]);
}

std::optional<AlertRule> AlertRepository::find_by_id(const std::string& id) {
    auto rows = db::get_db_client()->execSqlSync(
        "SELECT " + kColumns + " FROM alert_rules WHERE id=$1::UUID", id.c_str());
    if (rows.empty()) return std::nullopt;
    return to_rule(rows[0]);
}

std::vector<AlertRule> AlertRepository::list() {
    return to_rules(db::get_db_client()->execSqlSync(
        "SELECT " + kColumns + " FROM alert_rules ORDER BY created_at"));
}

std::vector<AlertRule> AlertRepository::enabled_for(const std::string& module_id) {
    return to_rules(db::get_db_client()->execSqlSync(
        "SELECT " + kColumns + " FROM alert_rules WHERE enabled AND module_id=$1",
        module_id.c_str()));
}

void AlertRepository::update(const AlertRule& rule) {
    db::get_db_client()->execSqlSync(
        "UPDATE alert_rules SET module_id=$1, field_path=$2, operator=$3,"
        " threshold=$4::FLOAT8, severity=$5, enabled=$6, updated_at=NOW()"
        " WHERE id=$7::UUID",
        rule.module_id.c_str(), rule.field_path.c_str(), rule.op.c_str(),
        std::to_string(rule.threshold), rule.severity.c_str(), rule.enabled,
        rule.id.c_str());
}

bool AlertRepository::remove(const std::string& id) {
    auto rows = db::get_db_client()->execSqlSync(
        "DELETE FROM alert_rules WHERE id=$1::UUID RETURNING id", id.c_str());
    return !rows.empty();
}

}  // namespace zion
