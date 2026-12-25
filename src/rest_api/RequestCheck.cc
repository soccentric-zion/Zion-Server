#include "rest_api/RequestCheck.h"

#include "util/Errors.h"
#include "util/Uuid.h"

#include <json/json.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <regex>
#include <string>

namespace zion::rest {
namespace {

drogon::HttpResponsePtr error(drogon::HttpStatusCode code, const std::string& what) {
    Json::Value body;
    body["error"] = what;
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(code);
    return resp;
}

// Zero or more, and small enough for an int.
bool is_count(const std::string& s) {
    int n = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
    return ec == std::errc{} && end == s.data() + s.size() && n >= 0;
}

// An ISO 8601 date, with or without a time and a zone, also as the server
// writes times itself ("2026-01-02 15:04:05.5+00").
bool is_time(const std::string& s) {
    static const std::regex kTime{
        R"((\d{4})-(\d\d)-(\d\d)([T ](\d\d):(\d\d)(:(\d\d)(\.\d+)?)?(Z|[+-](0\d|1[0-4])(:?[0-5]\d)?)?)?)"};
    std::smatch m;
    if (!std::regex_match(s, m, kTime)) return false;
    const auto n = [&m](int i) { return m[i].matched ? std::stoi(m[i].str()) : 0; };
    const std::chrono::year_month_day date{std::chrono::year{n(1)},
                                           std::chrono::month(n(2)),
                                           std::chrono::day(n(3))};
    return n(1) > 0 && date.ok() && n(5) < 24 && n(6) < 60 && n(8) < 60;
}

// The part of the path that has to be a UUID, or "" if there is none.
// Runs are checked in RunId.cc.
std::string path_id(std::string path) {
    std::transform(path.begin(), path.end(), path.begin(),
                   [](unsigned char c) { return std::tolower(c); });  // as routing does
    static const std::regex kWithId{
        "/api/v1/(?:(?:configs|templates|schedules|alerts|auth/tokens|logs/bookmarks)/([^/]+)"
        "(?:/[^/]+)?|notifications/([^/]+)/read)/?"};
    std::smatch m;
    if (!std::regex_match(path, m, kWithId)) return "";
    return m[1].matched ? m[1].str() : m[2].str();
}

}  // namespace

drogon::HttpResponsePtr check_request(const drogon::HttpRequestPtr& req) {
    if (const auto id = path_id(req->path()); !id.empty() && !util::is_valid_uuid(id)) {
        return error(drogon::k404NotFound, "not found: " + id);
    }
    for (const char* name : {"limit", "offset"}) {
        const auto& value = req->getParameter(name);
        if (!value.empty() && !is_count(value)) {
            return error(drogon::k400BadRequest,
                         std::string{name} + " must be a whole number, zero or more");
        }
    }
    for (const char* name : {"from", "to", "since", "until", "after"}) {
        const auto& value = req->getParameter(name);
        if (!value.empty() && !is_time(value)) {
            return error(drogon::k400BadRequest, std::string{name} + " must be a time");
        }
    }
    const auto& run_id = req->getParameter("run_id");
    if (!run_id.empty() && !util::is_valid_uuid(run_id)) {
        return error(drogon::k400BadRequest, "run_id must be a run id");
    }
    return nullptr;
}

void answer_exception(const std::exception& e, const drogon::HttpRequestPtr& req,
                      std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    if (dynamic_cast<const NotFoundError*>(&e)) {
        cb(error(drogon::k404NotFound, e.what()));
        return;
    }
    spdlog::error("unhandled exception in {}: {}", req->path(), e.what());
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k500InternalServerError);
    cb(resp);
}

void require_readable_requests() {
    drogon::app().setExceptionHandler(answer_exception);
    drogon::app().registerPreHandlingAdvice(
        [](const drogon::HttpRequestPtr& req, drogon::AdviceCallback&& refuse,
           drogon::AdviceChainCallback&& go_on) {
            if (auto resp = check_request(req)) {
                refuse(resp);
            } else {
                go_on();
            }
        });
}

}  // namespace zion::rest
