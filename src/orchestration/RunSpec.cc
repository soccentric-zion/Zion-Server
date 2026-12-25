#include "orchestration/RunSpec.h"

#include "util/Errors.h"
#include "util/ModeName.h"

#include <set>
#include <sstream>

namespace zion::orchestration {

namespace {

Json::Value parse(const std::string& text, const std::string& what) {
    Json::Value out;
    std::string errors;
    std::istringstream in{text};
    if (!Json::parseFromStream(Json::CharReaderBuilder{}, in, &out, &errors)) {
        throw ValidationError(what + " is not valid JSON");
    }
    return out;
}

Json::Value test_names(const Json::Value& entry, const std::string& module_id) {
    // The Dashboard puts them inside the module's config.
    const Json::Value names = entry.isMember("test_names") ? entry["test_names"]
                              : entry["config"].isObject() ? entry["config"]["test_names"]
                                                           : Json::Value{};
    Json::Value out{Json::arrayValue};
    if (names.isNull()) return out;
    if (!names.isArray()) throw ValidationError(module_id + ": test_names is not a list");
    for (const auto& n : names) {
        if (!n.isString()) throw ValidationError(module_id + ": test_names is not a list of names");
        out.append(n);
    }
    return out;
}

}  // namespace

Json::Value build_run_spec(const TestConfig& config, const std::string& mode,
                           const ModuleRegistry& registry) {
    if (util::mode_number(mode) == 0) throw ValidationError("unknown mode '" + mode + "'");

    const Json::Value common = parse(config.common_config_json, "common_config");
    const Json::Value entries = parse(config.modules_json, "modules");
    if (!entries.isArray()) throw ValidationError("modules is not a list");

    Json::Value spec{Json::objectValue};
    spec["config_id"] = config.id;
    spec["mode"] = mode;
    for (const char* key : {"interval_ms", "duration_ms", "poll_interval_ms"}) {
        const Json::Value v = common.isObject() ? common[key] : Json::Value{};
        if (!v.isNull() && !(v.isIntegral() && v.asInt64() >= 0)) {
            throw ValidationError(std::string{key} + " must be a positive number");
        }
        spec[key] = v.isNull() ? Json::Value{0} : v;
    }
    spec["run_forever"] = common.isObject() && common["run_forever"].isBool() &&
                          common["run_forever"].asBool();

    Json::Value modules{Json::arrayValue};
    std::set<std::string> seen;
    for (const auto& entry : entries) {
        if (!entry.isObject() || !entry["module_id"].isString()) {
            throw ValidationError("every module needs a module_id");
        }
        if (entry["enabled"].isBool() && !entry["enabled"].asBool()) continue;
        const std::string id = entry["module_id"].asString();
        if (!registry.has(id)) throw ValidationError("unknown module '" + id + "'");
        if (!seen.insert(id).second) throw ValidationError("module '" + id + "' is listed twice");
        Json::Value module = entry;
        module["test_names"] = test_names(entry, id);
        modules.append(std::move(module));
    }
    if (modules.empty()) throw ValidationError("the config selects no modules");
    spec["modules"] = std::move(modules);
    return spec;
}

}  // namespace zion::orchestration
