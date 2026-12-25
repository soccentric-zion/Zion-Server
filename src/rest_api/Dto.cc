#include "rest_api/Dto.h"

#include "util/ResultConvert.h"

#include <drogon/utils/Utilities.h>

#include <sstream>

namespace zion::rest {

Json::Value run_to_json(const Run& r) {
    Json::Value v;
    v["id"]               = r.id;
    v["name"]             = r.name;
    v["description"]      = r.description;
    v["mode"]             = r.mode;
    v["status"]           = r.status;
    v["baseline_flag"]    = r.baseline_flag;
    v["notes"]            = r.notes;
    v["error_message"]    = r.error_message;
    v["created_at"]       = r.created_at;
    v["created_by"]       = r.created_by;
    v["started_at"]       = r.started_at;
    v["ended_at"]         = r.ended_at;
    if (!r.tags_json.empty() && r.tags_json != "null") {
        Json::CharReaderBuilder rb;
        Json::Value tags;
        std::string errs;
        std::istringstream ss(r.tags_json);
        if (Json::parseFromStream(rb, ss, &tags, &errs)) v["tags"] = tags;
        else v["tags"] = Json::objectValue;
    } else {
        v["tags"] = Json::objectValue;
    }
    // The modules and tests this run executes.
    Json::Value selection;
    std::string errs;
    std::istringstream snapshot(r.test_config_snapshot_json);
    if (Json::parseFromStream(Json::CharReaderBuilder{}, snapshot, &selection, &errs)) {
        v["selection"] = selection;
    }
    return v;
}

// Build the canonical REST result DTO.
Json::Value result_to_json(const Result& r) {
    Json::Value o;
    o["id"]               = r.id;
    o["run_id"]           = r.run_id;
    o["module_id"]        = r.module_id;
    o["module_version"]   = r.module_version;
    o["test_id"]          = r.test_id;
    o["name"]             = r.test_name;
    o["sequence"]         = static_cast<Json::Int64>(r.sequence);
    o["timestamp"]        = r.timestamp;
    o["duration_ns"]      = static_cast<Json::Int64>(r.duration_ns);
    o["status"]           = util::status_to_string(r.status);
    o["severity"]         = util::severity_to_string(r.severity);
    o["error_message"]    = r.error_message;
    o["mode"]             = r.mode;

    // JSONB typed maps — parse from stored string or emit empty object.
    auto parse_or_empty = [](const std::string& s) {
        return util::parse_typed_map_json(s);
    };
    o["reason"]     = parse_or_empty(r.reason_json);
    o["metrics"]    = parse_or_empty(r.metrics_json);
    o["monitoring"] = parse_or_empty(r.monitoring_json);
    o["event"]      = parse_or_empty(r.event_json);

    // Subtests (in-memory, populated when caller uses get_subtests).
    Json::Value subtests_arr{Json::arrayValue};
    for (const auto& sub : r.subtests) subtests_arr.append(result_to_json(sub));
    o["subtests"] = subtests_arr;

    o["payload_type_url"] = r.payload_type_url;
    // payload bytes as base64.
    if (!r.payload_bytes.empty()) {
        o["payload_b64"] = drogon::utils::base64Encode(
            reinterpret_cast<const unsigned char*>(r.payload_bytes.data()),
            static_cast<unsigned int>(r.payload_bytes.size()));
    } else {
        o["payload_b64"] = "";
    }
    return o;
}

}  // namespace zion::rest
