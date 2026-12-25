#include "services/ThresholdService.h"
#include "util/ResultConvert.h"
#include "db/DbClient.h"
#include "util/Errors.h"

#include <spdlog/spdlog.h>
#include <json/json.h>
#include <sstream>
#include <stdexcept>

namespace zion {

// ── Threshold evaluation ─────────────────────────────────────────────────────

// static
Json::Value ThresholdService::extract_metric(const Json::Value& root,
                                               const std::string& key) {
    if (!root.isMember(key)) return Json::nullValue;
    return root[key];
}

// static
bool ThresholdService::compare(const Json::Value& lhs, const std::string& op,
                                const Json::Value& rhs) {
    if (lhs.isNull() || rhs.isNull())
        return false;

    // Extract the typed value objects.
    const std::string ltype = lhs.get("type", "").asString();
    const std::string rtype = rhs.get("type", "").asString();

    if (op == "EQ" || op == "NE") {
        // EQ/NE: both sides must be the same type.
        if (ltype != rtype)
            throw ThresholdTypeError("EQ/NE requires matching types: " + ltype + " vs " + rtype);

        bool equal;
        if (ltype == "bool")   equal = (lhs["value"].asBool()   == rhs["value"].asBool());
        else if (ltype == "int")    equal = (lhs["value"].asInt64()  == rhs["value"].asInt64());
        else if (ltype == "double") equal = (lhs["value"].asDouble() == rhs["value"].asDouble());
        else                        equal = (lhs["value"].asString() == rhs["value"].asString());

        return (op == "EQ") ? equal : !equal;
    }

    // Numeric ops: both sides must be numeric.
    bool lnum = (ltype == "double" || ltype == "int");
    bool rnum = (rtype == "double" || rtype == "int");
    if (!lnum || !rnum)
        throw ThresholdTypeError("Numeric op " + op + " requires numeric types, got " + ltype + "/" + rtype);

    double lv = lhs["value"].asDouble();
    double rv = rhs["value"].asDouble();

    if (op == "GT") return lv >  rv;
    if (op == "LT") return lv <  rv;
    if (op == "GE") return lv >= rv;
    if (op == "LE") return lv <= rv;

    throw std::runtime_error("Unknown threshold op: " + op);
}

int ThresholdService::evaluate(const Result& result) {
    // Load thresholds for this module/test from the DB.
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "SELECT id, module_id, test_id, metric_key, op, value_json::TEXT"
        " FROM thresholds WHERE module_id = $1 AND test_id = $2",
        result.module_id.c_str(), result.test_id.c_str());

    if (rows.empty()) return 0;

    // Parse the result's metrics.
    Json::Value metrics_root = util::parse_typed_map_json(result.metrics_json);

    int crossings = 0;
    for (const auto& r : rows) {
        ThresholdRule rule;
        rule.id         = r["id"].as<std::string>();
        rule.module_id  = r["module_id"].as<std::string>();
        rule.test_id    = r["test_id"].as<std::string>();
        rule.metric_key = r["metric_key"].as<std::string>();
        rule.op         = r["op"].as<std::string>();

        Json::CharReaderBuilder rb;
        std::string vj = r["value_json"].as<std::string>();
        std::istringstream ss(vj);
        std::string errs;
        Json::parseFromStream(rb, ss, &rule.value_json, &errs);

        Json::Value lhs = extract_metric(metrics_root, rule.metric_key);
        if (lhs.isNull()) continue;

        bool crossed = false;
        try {
            crossed = compare(lhs, rule.op, rule.value_json);
        } catch (const ThresholdTypeError& e) {
            spdlog::warn("threshold: type error for rule {} key={}: {}",
                         rule.id, rule.metric_key, e.what());
            continue;
        }

        if (crossed) {
            ++crossings;
            Json::Value payload;
            payload["run_id"]     = result.run_id;
            payload["module_id"]  = result.module_id;
            payload["test_id"]    = result.test_id;
            payload["metric_key"] = rule.metric_key;
            payload["op"]         = rule.op;
            // A long run would otherwise raise the same notification at every tick.
            if (notif_repo_.raised("result.threshold_crossed", Json::FastWriter{}.write(payload))) {
                continue;
            }
            payload["result_id"]  = result.id;
            notif_repo_.create("result.threshold_crossed", Json::FastWriter{}.write(payload));
            spdlog::info("threshold: crossed — run_id={} module_id={} test_id={} key={} op={}",
                         result.run_id, result.module_id, result.test_id,
                         rule.metric_key, rule.op);
        }
    }
    return crossings;
}

// ── CRUD ─────────────────────────────────────────────────────────────────────

namespace {

const std::string kColumns = "id, module_id, test_id, metric_key, op, value_json::TEXT";

ThresholdRule row_to_rule(const drogon::orm::Row& r) {
    ThresholdRule rule;
    rule.id         = r["id"].as<std::string>();
    rule.module_id  = r["module_id"].as<std::string>();
    rule.test_id    = r["test_id"].as<std::string>();
    rule.metric_key = r["metric_key"].as<std::string>();
    rule.op         = r["op"].as<std::string>();
    std::istringstream ss{r["value_json"].as<std::string>()};
    std::string errs;
    Json::parseFromStream(Json::CharReaderBuilder{}, ss, &rule.value_json, &errs);
    return rule;
}

// Runs a write, naming a clash with the unique constraint.
template <class Write>
auto refusing_duplicates(Write write) {
    try {
        return write();
    } catch (const drogon::orm::DrogonDbException& e) {
        if (std::string{e.base().what()}.find("unique") != std::string::npos) {
            throw ConflictError("there is already a rule for this metric and op");
        }
        throw;
    }
}

}  // namespace

ThresholdRule ThresholdService::create_rule(const std::string& module_id,
                                             const std::string& test_id,
                                             const std::string& metric_key,
                                             const std::string& op,
                                             const Json::Value& value_json) {
    const std::string vj = Json::FastWriter{}.write(value_json);
    return refusing_duplicates([&] {
        return row_to_rule(db::get_db_client()->execSqlSync(
            "INSERT INTO thresholds (module_id, test_id, metric_key, op, value_json)"
            " VALUES ($1, $2, $3, $4, $5::JSONB) RETURNING " + kColumns,
            module_id.c_str(), test_id.c_str(), metric_key.c_str(), op.c_str(),
            vj.c_str())[0]);
    });
}

ThresholdRule ThresholdService::get_rule(const std::string& id) {
    const auto rows = db::get_db_client()->execSqlSync(
        "SELECT " + kColumns + " FROM thresholds WHERE id = $1::UUID", id.c_str());
    if (rows.empty()) throw NotFoundError("threshold " + id);
    return row_to_rule(rows[0]);
}

std::vector<ThresholdRule> ThresholdService::list_rules(const std::string& module_id,
                                                          const std::string& test_id) {
    const auto rows = db::get_db_client()->execSqlSync(
        "SELECT " + kColumns + " FROM thresholds"
        " WHERE ($1 = '' OR module_id = $1) AND ($2 = '' OR test_id = $2)"
        " ORDER BY module_id, test_id, metric_key, op",
        module_id.c_str(), test_id.c_str());

    std::vector<ThresholdRule> out;
    for (const auto& r : rows) out.push_back(row_to_rule(r));
    return out;
}

void ThresholdService::update_rule(const ThresholdRule& rule) {
    const std::string vj = Json::FastWriter{}.write(rule.value_json);
    const auto done = refusing_duplicates([&] {
        return db::get_db_client()->execSqlSync(
            "UPDATE thresholds SET module_id=$1, test_id=$2, metric_key=$3, op=$4,"
            "  value_json=$5::JSONB, updated_at=NOW() WHERE id = $6::UUID",
            rule.module_id.c_str(), rule.test_id.c_str(), rule.metric_key.c_str(),
            rule.op.c_str(), vj.c_str(), rule.id.c_str());
    });
    if (done.affectedRows() == 0) throw NotFoundError("threshold " + rule.id);
}

void ThresholdService::delete_rule(const std::string& id) {
    const auto done = db::get_db_client()->execSqlSync(
        "DELETE FROM thresholds WHERE id = $1::UUID", id.c_str());
    if (done.affectedRows() == 0) throw NotFoundError("threshold " + id);
}

}  // namespace zion
