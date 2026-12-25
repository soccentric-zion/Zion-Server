// Query values the server has to turn down before it reads anything.
#include "rest_api/controllers/ModulesController.h"
#include <gtest/gtest.h>
#include <map>

namespace {

struct Api {
    zion::ModuleRegistry registry;
    zion::ModuleService modules{registry};
    zion::RunService runs;
    zion::CompareService compare;
    zion::rest::ModulesController controller{modules, runs, compare};
};

drogon::HttpRequestPtr request(const std::map<std::string, std::string>& query) {
    auto req = drogon::HttpRequest::newHttpRequest();
    for (const auto& [key, value] : query) req->setParameter(key, value);
    return req;
}

}  // namespace

TEST(BadQueryTest, TrendNeedsFromAndTo) {
    Api api;
    const std::string t = "2026-01-01T00:00:00Z";
    for (const auto& query : std::vector<std::map<std::string, std::string>>{
             {{"field", "v"}}, {{"field", "v"}, {"from", t}}, {{"field", "v"}, {"to", t}}}) {
        drogon::HttpResponsePtr resp;
        api.controller.trend(request(query), [&resp](const auto& r) { resp = r; }, "gpio");
        ASSERT_TRUE(resp);
        EXPECT_EQ(resp->getStatusCode(), drogon::k400BadRequest);
    }
}

TEST(BadQueryTest, DriftPctIsANumber) {
    Api api;
    for (const char* bad : {"abc", "5%", "nan", "1e999", "-1"}) {
        drogon::HttpResponsePtr resp;
        api.controller.compare_runs(request({{"drift_pct", bad}}),
                                    [&resp](const auto& r) { resp = r; }, "a", "b");
        ASSERT_TRUE(resp) << bad;
        EXPECT_EQ(resp->getStatusCode(), drogon::k400BadRequest) << bad;
    }
}
