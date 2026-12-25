#include "rest_api/controllers/SettingsController.h"
#include <drogon/HttpResponse.h>
#include "db/DbClient.h"

#include <drogon/orm/DbClient.h>
#include <json/json.h>
#include <algorithm>
#include <stdexcept>
#include <string>

namespace zion::rest {

static std::string read_setting(const std::string& key, const std::string& def) {
    auto rows = db::get_db_client()->execSqlSync(
        "SELECT value FROM app_settings WHERE key=$1", key.c_str());
    return rows.empty() ? def : rows[0]["value"].as<std::string>();
}

static void write_setting(const std::string& key, const std::string& value) {
    db::get_db_client()->execSqlSync(
        "INSERT INTO app_settings (key, value, updated_at) VALUES ($1,$2,NOW()) "
        "ON CONFLICT (key) DO UPDATE SET value=$2, updated_at=NOW()",
        key.c_str(), value.c_str());
}

void SettingsController::get_retention(
        const drogon::HttpRequestPtr& /*req*/,
        std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    Json::Value resp;
    try {
        resp["retention_days"]  = std::stoi(read_setting("retention_days", "90"));
        resp["max_run_results"] = std::stoi(read_setting("max_run_results", "0"));
    } catch (...) {
        resp["retention_days"]  = 90;
        resp["max_run_results"] = 0;
    }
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
            write_setting(key, std::to_string(std::max((*body)[key].asInt(), 0)));
        }
    }

    Json::Value resp;
    resp["retention_days"]  = std::stoi(read_setting("retention_days", "90"));
    resp["max_run_results"] = std::stoi(read_setting("max_run_results", "0"));
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}

}  // namespace zion::rest
