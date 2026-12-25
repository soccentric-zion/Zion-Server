// openapi.json lists exactly the routes the server registers.
#include "rest_api/DrogonAppFactory.h"
#include "rest_api/controllers/HealthController.h"
#include <drogon/drogon.h>
#include <gtest/gtest.h>
#include <json/json.h>
#include <algorithm>
#include <cctype>
#include <regex>
#include <set>
#include <sstream>

namespace {

// "get /api/v1/runs/{}": parameter names and letter case do not matter.
std::string operation(std::string method, const std::string& path) {
    std::string out = method + " " +
                      std::regex_replace(path, std::regex{R"(\{[^}]*\}|\(\[\^/\]\*\))"}, "{}");
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return out;
}

std::set<std::string> registered_operations() {
    static const zion::Settings settings;
    static zion::ModuleRegistry registry;
    static zion::AuthService auth{settings.auth};
    static zion::RunService runs;
    static zion::LogService logs;
    static zion::ModuleService modules{registry};
    static zion::TargetService targets;
    static zion::ConfigService configs;
    static zion::TemplateService templates;
    static zion::ScheduleService schedules;
    static zion::NotificationService notifications{settings.smtp};
    static zion::CompareService compare;
    static zion::orchestration::BoardService board{targets, runs, registry};
    zion::rest::configure_drogon_app(settings, auth, runs, logs, modules, targets, configs,
                                     templates, schedules, notifications, compare, board);

    std::set<std::string> out;
    for (const auto& [path, method, description] : drogon::app().getHandlersInfo()) {
        const char* name = method == drogon::Get      ? "get"
                           : method == drogon::Post   ? "post"
                           : method == drogon::Put    ? "put"
                           : method == drogon::Patch  ? "patch"
                           : method == drogon::Delete ? "delete"
                                                      : "other";
        out.insert(operation(name, path));
    }
    return out;
}

}  // namespace

TEST(OpenApiRoutesTest, DocumentAndRoutesMatch) {
    zion::rest::HealthController api;
    drogon::HttpResponsePtr resp;
    api.openapi(drogon::HttpRequest::newHttpRequest(),
                [&resp](const drogon::HttpResponsePtr& r) { resp = r; });
    std::istringstream body{std::string{resp->getBody()}};
    Json::Value doc;
    std::string errs;
    ASSERT_TRUE(Json::parseFromStream(Json::CharReaderBuilder{}, body, &doc, &errs)) << errs;

    const auto routes = registered_operations();
    const std::string base = doc["servers"][0]["url"].asString();
    std::set<std::string> documented;
    for (const auto& path : doc["paths"].getMemberNames()) {
        for (const auto& method : doc["paths"][path].getMemberNames()) {
            documented.insert(operation(method, base + path));
        }
    }
    for (const auto& op : documented) EXPECT_EQ(routes.count(op), 1u) << "no route: " << op;
    for (const auto& route : routes) {
        EXPECT_EQ(documented.count(route), 1u) << "not in openapi.json: " << route;
    }
}
