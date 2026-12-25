#include "rest_api/controllers/SettingsController.h"
#include <drogon/HttpResponse.h>
#include <json/json.h>
#include <algorithm>
#include <string>

namespace zion::rest {

void SettingsController::get_retention(
        const drogon::HttpRequestPtr& /*req*/,
        std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    Json::Value resp;
    resp["retention_days"]  = settings_.get_int("retention_days", 90);
    resp["max_run_results"] = settings_.get_int("max_run_results", 0);
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}

void SettingsController::put_retention(
        const drogon::HttpRequestPtr& req,
        std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    auto body = req->getJsonObject();
    if (!body) {
        Json::Value err; err["error"] = "invalid JSON";
        auto r = drogon::HttpResponse::newHttpJsonResponse(err);
        r->setStatusCode(drogon::k400BadRequest);
        cb(r); return;
    }

    // Both are checked before either is saved.
    for (const char* key : {"retention_days", "max_run_results"}) {
        if (body->isMember(key) && !(*body)[key].isInt()) {
            Json::Value err; err["error"] = std::string(key) + " must be a whole number";
            auto r = drogon::HttpResponse::newHttpJsonResponse(err);
            r->setStatusCode(drogon::k422UnprocessableEntity);
            cb(r); return;
        }
    }
    for (const char* key : {"retention_days", "max_run_results"}) {
        if (body->isMember(key)) {
            settings_.set_int(key, std::max((*body)[key].asInt(), 0));
        }
    }

    Json::Value resp;
    resp["retention_days"]  = settings_.get_int("retention_days", 90);
    resp["max_run_results"] = settings_.get_int("max_run_results", 0);
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}

}  // namespace zion::rest
