#pragma once
// rest_api/controllers/SettingsController.h — manages runtime-mutable server
// settings (data retention, etc.).  Backed by the app_settings DB table.

#include "repositories/SettingsRepository.h"

#include <drogon/HttpController.h>

namespace zion::rest {

class SettingsController : public drogon::HttpController<SettingsController, false> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(SettingsController::get_retention, "/api/v1/settings/retention", drogon::Get);
    ADD_METHOD_TO(SettingsController::put_retention, "/api/v1/settings/retention", drogon::Put);
    METHOD_LIST_END

    void get_retention(const drogon::HttpRequestPtr& req,
                       std::function<void(const drogon::HttpResponsePtr&)>&& cb);

    void put_retention(const drogon::HttpRequestPtr& req,
                       std::function<void(const drogon::HttpResponsePtr&)>&& cb);

private:
    SettingsRepository settings_;
};

}  // namespace zion::rest
