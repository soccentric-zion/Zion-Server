// rest_api/controllers/ThresholdsController.cc
#include "rest_api/controllers/ThresholdsController.h"
#include "util/Errors.h"

#include <drogon/HttpResponse.h>
#include <json/json.h>

#include <set>

namespace zion::rest {
namespace {

using Callback = std::function<void(const drogon::HttpResponsePtr&)>;

Json::Value to_json(const ThresholdRule& r) {
    Json::Value v;
    v["id"]         = r.id;
    v["module_id"]  = r.module_id;
    v["test_id"]    = r.test_id;
    v["metric_key"] = r.metric_key;
    v["op"]         = r.op;
    v["value"]      = r.value_json;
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
void apply(const Json::Value& in, ThresholdRule& rule) {
    if (!in.isObject()) throw ValidationError("the body must be an object");
    auto text = [&in](const char* key, std::string& out) {
        if (in.isMember(key)) {
            if (!in[key].isString()) throw ValidationError(std::string{key} + " must be text");
            out = in[key].asString();
        }
        if (out.empty()) throw ValidationError(std::string{key} + " is needed");
    };
    text("module_id", rule.module_id);
    text("test_id", rule.test_id);
    text("metric_key", rule.metric_key);
    text("op", rule.op);
    if (in.isMember("value")) rule.value_json = in["value"];

    static const std::set<std::string> kOps{"GT", "LT", "GE", "LE", "EQ", "NE"};
    if (!kOps.count(rule.op)) throw ValidationError("op must be GT, LT, GE, LE, EQ or NE");

    const Json::Value& v = rule.value_json;
    if (!v.isObject() || !v["type"].isString()) {
        throw ValidationError(R"(value must be {"type": ..., "value": ...})");
    }
    const std::string type = v["type"].asString();
    const Json::Value& x = v["value"];
    const bool number = !x.isBool() && x.isNumeric();
    if (!((type == "bool" && x.isBool()) || (type == "int" && number && x.isInt64()) ||
          (type == "double" && number) || (type == "string" && x.isString()))) {
        throw ValidationError("value.type must be bool, int, double or string and fit value.value");
    }
    if (rule.op != "EQ" && rule.op != "NE" && type != "int" && type != "double") {
        throw ValidationError(rule.op + " needs an int or double value");
    }
}

}  // namespace

void ThresholdsController::list(const drogon::HttpRequestPtr& req, Callback&& cb) {
    Json::Value rules{Json::arrayValue};
    for (const auto& r : svc_.list_rules(req->getParameter("module_id"),
                                         req->getParameter("test_id"))) {
        rules.append(to_json(r));
    }
    Json::Value body;
    body["total"] = rules.size();
    body["thresholds"] = std::move(rules);
    reply(cb, body);
}

void ThresholdsController::create(const drogon::HttpRequestPtr& req, Callback&& cb) {
    const auto in = req->getJsonObject();
    if (!in) return refuse(cb, drogon::k400BadRequest, "invalid json");
    ThresholdRule rule;
    try {
        apply(*in, rule);
        rule = svc_.create_rule(rule.module_id, rule.test_id, rule.metric_key, rule.op,
                                rule.value_json);
    } catch (const ValidationError& e) {
        return refuse(cb, drogon::k422UnprocessableEntity, e.what());
    } catch (const ConflictError& e) {
        return refuse(cb, drogon::k409Conflict, e.what());
    }
    reply(cb, to_json(rule), drogon::k201Created);
}

void ThresholdsController::get(const drogon::HttpRequestPtr& /*req*/, Callback&& cb,
                               std::string id) {
    reply(cb, to_json(svc_.get_rule(id)));  // NotFoundError answers 404
}

void ThresholdsController::update(const drogon::HttpRequestPtr& req, Callback&& cb,
                                  std::string id) {
    auto rule = svc_.get_rule(id);
    const auto in = req->getJsonObject();
    if (!in) return refuse(cb, drogon::k400BadRequest, "invalid json");
    try {
        apply(*in, rule);
        svc_.update_rule(rule);
    } catch (const ValidationError& e) {
        return refuse(cb, drogon::k422UnprocessableEntity, e.what());
    } catch (const ConflictError& e) {
        return refuse(cb, drogon::k409Conflict, e.what());
    }
    reply(cb, to_json(rule));
}

void ThresholdsController::remove(const drogon::HttpRequestPtr& /*req*/, Callback&& cb,
                                  std::string id) {
    svc_.delete_rule(id);
    Json::Value body;
    body["ok"] = true;
    reply(cb, body);
}

}  // namespace zion::rest
