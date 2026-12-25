#pragma once
// rest_api/controllers/ThresholdsController.h — CRUD for metric thresholds.
#include "services/ThresholdService.h"

#include <drogon/HttpController.h>

#include <functional>
#include <string>

namespace zion::rest {

class ThresholdsController : public drogon::HttpController<ThresholdsController, false> {
public:
    explicit ThresholdsController(ThresholdService& svc) : svc_(svc) {}

    METHOD_LIST_BEGIN
    ADD_METHOD_TO(ThresholdsController::list,   "/api/v1/thresholds",      drogon::Get);
    ADD_METHOD_TO(ThresholdsController::create, "/api/v1/thresholds",      drogon::Post);
    ADD_METHOD_TO(ThresholdsController::get,    "/api/v1/thresholds/{id}", drogon::Get);
    ADD_METHOD_TO(ThresholdsController::update, "/api/v1/thresholds/{id}", drogon::Put);
    ADD_METHOD_TO(ThresholdsController::remove, "/api/v1/thresholds/{id}", drogon::Delete);
    METHOD_LIST_END

    void list(const drogon::HttpRequestPtr&,
              std::function<void(const drogon::HttpResponsePtr&)>&&);
    void create(const drogon::HttpRequestPtr&,
                std::function<void(const drogon::HttpResponsePtr&)>&&);
    void get(const drogon::HttpRequestPtr&,
             std::function<void(const drogon::HttpResponsePtr&)>&&,
             std::string id);
    void update(const drogon::HttpRequestPtr&,
                std::function<void(const drogon::HttpResponsePtr&)>&&,
                std::string id);
    void remove(const drogon::HttpRequestPtr&,
                std::function<void(const drogon::HttpResponsePtr&)>&&,
                std::string id);

private:
    ThresholdService& svc_;
};

}  // namespace zion::rest
