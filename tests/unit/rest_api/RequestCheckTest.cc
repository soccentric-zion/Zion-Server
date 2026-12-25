#include "rest_api/RequestCheck.h"
#include "util/Errors.h"
#include <gtest/gtest.h>

namespace {

const std::string kId = "11111111-1111-4111-8111-111111111111";

// 0 when the request is let through.
int refused(const std::string& path, const std::string& key = "", const std::string& value = "") {
    auto req = drogon::HttpRequest::newHttpRequest();
    req->setPath(path);
    if (!key.empty()) req->setParameter(key, value);
    const auto resp = zion::rest::check_request(req);
    return resp ? static_cast<int>(resp->getStatusCode()) : 0;
}

}  // namespace

TEST(RequestCheckTest, LimitAndOffsetAreCounts) {
    for (const char* key : {"limit", "offset"}) {
        for (const char* bad : {"x", "-1", "5x", "1.5", "99999999999"}) {
            EXPECT_EQ(refused("/api/v1/runs", key, bad), 400) << key << "=" << bad;
        }
        EXPECT_EQ(refused("/api/v1/runs", key, "0"), 0);
        EXPECT_EQ(refused("/api/v1/logs", key, "200"), 0);
    }
}

TEST(RequestCheckTest, TimeFiltersAreTimes) {
    for (const char* key : {"from", "to", "since", "until", "after"}) {
        for (const char* bad : {"x", "yesterday", "2026-13-01", "2026-02-30",
                                "2026-01-01T25:00:00Z", "2026-01-01T10:00:00Zx"}) {
            EXPECT_EQ(refused("/api/v1/logs", key, bad), 400) << key << "=" << bad;
        }
        for (const char* good : {"2026-01-02", "2026-01-02T15:04", "2026-01-02T15:04:05.000Z",
                                 "2026-01-02 15:04:05.697123+00", "2028-02-29T00:00:00+05:30"}) {
            EXPECT_EQ(refused("/api/v1/logs", key, good), 0) << good;
        }
    }
}

TEST(RequestCheckTest, IdsAreIds) {
    EXPECT_EQ(refused("/api/v1/logs", "run_id", "x"), 400);
    EXPECT_EQ(refused("/api/v1/logs", "run_id", kId), 0);
    for (const char* path : {"/api/v1/configs/x", "/api/v1/configs/x/archive",
                             "/api/v1/templates/x/instantiate", "/api/v1/schedules/x/enable",
                             "/api/v1/alerts/x", "/api/v1/auth/tokens/x", "/api/v1/thresholds/x",
                             "/api/v1/logs/bookmarks/x", "/api/v1/notifications/x/read",
                             "/API/V1/Configs/x"}) {
        EXPECT_EQ(refused(path), 404) << path;
    }
    for (const std::string path : {std::string{"/api/v1/configs/"} + kId,
                                   std::string{"/api/v1/notifications/count"},
                                   std::string{"/api/v1/notifications/read-all"},
                                   std::string{"/api/v1/logs/bookmarks"},
                                   std::string{"/api/v1/modules/gpio"}}) {
        EXPECT_EQ(refused(path), 0) << path;
    }
}

TEST(RequestCheckTest, MissingThingsAre404) {
    const auto answer = [](const std::exception& e) {
        drogon::HttpStatusCode code{};
        zion::rest::answer_exception(e, drogon::HttpRequest::newHttpRequest(),
                                     [&code](const auto& r) { code = r->getStatusCode(); });
        return code;
    };
    EXPECT_EQ(answer(zion::NotFoundError("config " + kId)), drogon::k404NotFound);
    EXPECT_EQ(answer(std::runtime_error("boom")), drogon::k500InternalServerError);
}
