// rest_api/controllers/AlertsController.cc
#include "rest_api/controllers/AlertsController.h"
#include "util/Errors.h"
#include "util/Uuid.h"

#include <drogon/HttpResponse.h>
#include <json/json.h>

#include <set>

namespace zion::rest {

namespace {

using Callback = std::function<void(const drogon::HttpResponsePtr&)>;

Json::Value to_json(const AlertRule& r) {
    Json::Value v;
    v["id"]         = r.id;
    v["module_id"]  = r.module_id;
    v["field_path"] = r.field_path;
    v["operator"]   = r.op;
    v["threshold"]  = r.threshold;
    v["severity"]   = r.severity;
    v["enabled"]    = r.enabled;
    v["created_at"] = r.created_at;
    return v;
}

void reply(const Callback& cb, const Json::Value& body,
           drogon::HttpStatusCode code = drogon::k200OK) {
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(code);
    cb(resp);
}

void refuse(const Callback& cb, drogon::HttpStatusCode code, const std::string& message) {
    Json::Value body;
    body["error"] = message;
    reply(cb, body, code);
}

// Copies the fields given in the request onto the rule and checks the result.
void apply(const Json::Value& in, AlertRule& rule) {
    auto text = [&in](const char* key, std::string& out) {
        if (!in.isMember(key)) return;
        if (!in[key].isString()) throw ValidationError(std::string{key} + " must be text");
        out = in[key].asString();
    };
    text("module_id", rule.module_id);
    text("field_path", rule.field_path);
    text("operator", rule.op);
    text("severity", rule.severity);
    if (in.isMember("threshold")) {
        if (!in["threshold"].isNumeric()) throw ValidationError("threshold must be a number");
        rule.threshold = in["threshold"].asDouble();
    }
    if (in.isMember("enabled")) {
        if (!in["enabled"].isBool()) throw ValidationError("enabled must be true or false");
        rule.enabled = in["enabled"].asBool();
    }
    if (rule.module_id.empty() || rule.field_path.empty()) {
        throw ValidationError("module_id and field_path are needed");
    }
    static const std::set<std::string> kOperators{">", "<", ">=", "<=", "=="};
    static const std::set<std::string> kSeverities{"info", "warning", "critical"};
    if (!kOperators.count(rule.op)) throw ValidationError("operator must be > < >= <= or ==");
    if (!kSeverities.count(rule.severity)) {
        throw ValidationError("severity must be info, warning or critical");
    }
}

}  // namespace

void AlertsController::list(const drogon::HttpRequestPtr& /*req*/, Callback&& cb) {
    Json::Value rules{Json::arrayValue};
    for (const auto& r : rules_.list()) rules.append(to_json(r));
    Json::Value body;
    body["total"] = rules.size();
    body["rules"] = std::move(rules);
    reply(cb, body);
}

void AlertsController::create(const drogon::HttpRequestPtr& req, Callback&& cb) {
    const auto in = req->getJsonObject();
    if (!in) return refuse(cb, drogon::k400BadRequest, "invalid json");
    AlertRule rule;
    rule.created_by = req->getAttributes()->get<std::string>("user_id");
    try {
        if (!in->isMember("threshold")) throw ValidationError("threshold is needed");
        apply(*in, rule);
    } catch (const ValidationError& e) {
        return refuse(cb, drogon::k422UnprocessableEntity, e.what());
    }
    reply(cb, to_json(rules_.create(rule)), drogon::k201Created);
}

void AlertsController::get(const drogon::HttpRequestPtr& /*req*/, Callback&& cb,
                            std::string id) {
    const auto rule = util::is_valid_uuid(id) ? rules_.find_by_id(id) : std::nullopt;
    if (!rule) return refuse(cb, drogon::k404NotFound, "not found");
    reply(cb, to_json(*rule));
}

void AlertsController::update(const drogon::HttpRequestPtr& req, Callback&& cb,
                               std::string id) {
    auto rule = util::is_valid_uuid(id) ? rules_.find_by_id(id) : std::nullopt;
    if (!rule) return refuse(cb, drogon::k404NotFound, "not found");
    const auto in = req->getJsonObject();
    if (!in) return refuse(cb, drogon::k400BadRequest, "invalid json");
    try {
        apply(*in, *rule);
    } catch (const ValidationError& e) {
        return refuse(cb, drogon::k422UnprocessableEntity, e.what());
    }
    rules_.update(*rule);
    reply(cb, to_json(*rule));
}

void AlertsController::remove(const drogon::HttpRequestPtr& /*req*/, Callback&& cb,
                               std::string id) {
    if (!util::is_valid_uuid(id) || !rules_.remove(id)) {
        return refuse(cb, drogon::k404NotFound, "not found");
    }
    Json::Value body;
    body["ok"] = true;
    reply(cb, body);
}

}  // namespace zion::rest
