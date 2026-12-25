#include "services/Alerts.h"

#include "db/DbClient.h"
#include "util/ResultConvert.h"

#include <drogon/orm/DbClient.h>
#include <json/json.h>
#include <spdlog/spdlog.h>

#include <optional>

namespace zion {

namespace {

// The number named by path: "key", "metrics.key" or "monitoring.key".
std::optional<double> value_of(const Result& result, const std::string& path) {
    const Json::Value metrics = util::parse_typed_map_json(result.metrics_json);
    const Json::Value monitoring = util::parse_typed_map_json(result.monitoring_json);
    auto read = [](const Json::Value& map, const std::string& key) -> std::optional<double> {
        if (!map.isObject() || !map.isMember(key)) return std::nullopt;
        const Json::Value& v = map[key].isObject() ? map[key]["value"] : map[key];
        if (v.isNumeric() || v.isBool()) return v.asDouble();
        return std::nullopt;
    };
    if (path.rfind("metrics.", 0) == 0) return read(metrics, path.substr(8));
    if (path.rfind("monitoring.", 0) == 0) return read(monitoring, path.substr(11));
    if (auto v = read(metrics, path)) return v;
    return read(monitoring, path);
}

bool meets(double value, const std::string& op, double threshold) {
    if (op == ">") return value > threshold;
    if (op == "<") return value < threshold;
    if (op == ">=") return value >= threshold;
    if (op == "<=") return value <= threshold;
    return value == threshold;
}

}  // namespace

void Alerts::check(const Result& result) {
    for (const auto& rule : rules_.enabled_for(result.module_id)) {
        const auto value = value_of(result, rule.field_path);
        if (!value || !meets(*value, rule.op, rule.threshold)) continue;
        // A long run would otherwise raise the same alert at every tick.
        const auto seen = db::get_db_client()->execSqlSync(
            "SELECT 1 FROM notifications WHERE kind='alert.raised'"
            " AND payload->>'rule_id'=$1 AND payload->>'run_id'=$2 LIMIT 1",
            rule.id.c_str(), result.run_id.c_str());
        if (!seen.empty()) continue;

        Json::Value payload;
        payload["rule_id"]    = rule.id;
        payload["run_id"]     = result.run_id;
        payload["result_id"]  = result.id;
        payload["module_id"]  = result.module_id;
        payload["test_id"]    = result.test_id;
        payload["field_path"] = rule.field_path;
        payload["operator"]   = rule.op;
        payload["threshold"]  = rule.threshold;
        payload["value"]      = *value;
        payload["severity"]   = rule.severity;
        notifications_.create("alert.raised", Json::FastWriter{}.write(payload));
        spdlog::info("alerts: rule {} met by run_id={}", rule.id, result.run_id);
    }
}

}  // namespace zion
