#include "rest_api/controllers/LogsController.h"
#include "util/Errors.h"
#include "util/Uuid.h"
#include <drogon/HttpAppFramework.h>
#include <drogon/HttpResponse.h>
#include <json/json.h>
#include <memory>
#include <mutex>

namespace zion::rest {

static Json::Value log_entry_to_json(const LogEntry& e) {
    Json::Value v;
    v["id"]        = e.id;
    v["run_id"]    = e.run_id;
    v["source"]    = e.source;
    v["level"]     = e.severity;
    v["severity"]  = e.severity;
    v["message"]   = e.message;
    v["timestamp"] = e.timestamp;
    return v;
}

LogsController::LogsController(LogService& svc) : svc_(svc) {}

void LogsController::list(const drogon::HttpRequestPtr& req,
                           std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                           std::string run_id) {
    LogFilter f;
    f.run_id = run_id;
    if (auto p = req->getParameter("q"); !p.empty()) f.query = p;
    if (auto p = req->getParameter("level"); !p.empty()) f.severity = p;
    if (auto p = req->getParameter("limit"); !p.empty()) f.limit = std::stoi(p);
    if (auto p = req->getParameter("offset"); !p.empty()) f.offset = std::stoi(p);

    auto entries = svc_.list(f);
    Json::Value arr{Json::arrayValue};
    for (const auto& e : entries) arr.append(log_entry_to_json(e));
    Json::Value resp;
    resp["logs"] = arr;
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}


namespace {
// What one viewer of the live tail shares with the log service.
struct Tail {
    std::mutex                               mutex;
    std::shared_ptr<drogon::ResponseStream>  out;
    bool                                     gone = false;

    void write(const std::string& text) {
        std::lock_guard lock{mutex};
        if (!gone && !out->send(text)) gone = true;
    }
};
}  // namespace

void LogsController::tail(const drogon::HttpRequestPtr& /*req*/,
                           std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                           std::string run_id) {
    auto resp = drogon::HttpResponse::newAsyncStreamResponse(
        [&svc = svc_, run_id](drogon::ResponseStreamPtr out) {
            auto tail = std::make_shared<Tail>();
            tail->out = std::move(out);
            tail->write("event: connected\ndata: {\"status\":\"connected\"}\n\n");
            const uint64_t sub_id = svc.subscribe([tail, run_id](const LogEntry& e) {
                if (!run_id.empty() && e.run_id != run_id) return;
                Json::StreamWriterBuilder builder;
                builder["indentation"] = "";
                tail->write("event: log\ndata: " +
                            Json::writeString(builder, log_entry_to_json(e)) + "\n\n");
            });
            auto* loop = drogon::app().getLoop();
            auto timer = std::make_shared<trantor::TimerId>();
            *timer = loop->runEvery(15.0, [&svc, tail, sub_id, loop, timer] {
                tail->write(": keepalive\n\n");
                if (std::lock_guard lock{tail->mutex}; !tail->gone) return;
                svc.unsubscribe(sub_id);
                loop->invalidateTimer(*timer);
            });
        });
    resp->setContentTypeString("text/event-stream");
    resp->addHeader("Cache-Control", "no-cache");
    cb(resp);
}

void LogsController::global_list(const drogon::HttpRequestPtr& req,
                                  std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    LogFilter f;
    if (auto p = req->getParameter("source"); !p.empty())  f.source   = p;
    if (auto p = req->getParameter("level");  !p.empty())  f.severity = p;
    if (auto p = req->getParameter("run_id"); !p.empty())  f.run_id   = p;
    if (auto p = req->getParameter("query");  !p.empty())  f.query    = p;
    if (auto p = req->getParameter("after");  !p.empty())  f.from_ts  = p;
    if (auto p = req->getParameter("limit");  !p.empty())  f.limit    = std::stoi(p);
    if (auto p = req->getParameter("offset"); !p.empty())  f.offset   = std::stoi(p);

    auto entries = svc_.list(f);
    Json::Value arr{Json::arrayValue};
    for (const auto& e : entries) arr.append(log_entry_to_json(e));
    Json::Value resp;
    resp["logs"]  = arr;
    resp["total"] = static_cast<int>(entries.size());
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}

void LogsController::search(const drogon::HttpRequestPtr& req,
                             std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    LogFilter f;
    if (auto p = req->getParameter("q");      !p.empty()) f.query  = p;
    if (auto p = req->getParameter("run_id"); !p.empty()) f.run_id = p;
    if (auto p = req->getParameter("limit");  !p.empty()) f.limit  = std::stoi(p);
    f.limit = std::min(f.limit, 500);

    auto entries = svc_.list(f);
    Json::Value arr{Json::arrayValue};
    for (const auto& e : entries) arr.append(log_entry_to_json(e));
    Json::Value resp;
    resp["logs"]  = arr;
    resp["total"] = static_cast<int>(entries.size());
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}

void LogsController::list_bookmarks(const drogon::HttpRequestPtr& req,
                                     std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    auto items = svc_.list_bookmarks(user_id);
    Json::Value arr{Json::arrayValue};
    for (const auto& b : items) {
        Json::Value v;
        v["id"]         = b.id;
        v["log_id"]     = b.log_id;
        v["note"]       = b.note;
        v["created_at"] = b.created_at;
        arr.append(v);
    }
    Json::Value resp;
    resp["bookmarks"] = arr;
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}

void LogsController::create_bookmark(const drogon::HttpRequestPtr& req,
                                      std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    auto body = req->getJsonObject();
    std::string log_id = body ? (*body)["log_id"].asString() : "";
    std::string note   = body ? (*body)["note"].asString()   : "";
    const auto refuse = [&cb](drogon::HttpStatusCode code, const std::string& what) {
        Json::Value err; err["error"] = what;
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(code);
        cb(resp);
    };
    if (!util::is_valid_uuid(log_id)) {
        refuse(drogon::k400BadRequest, "log_id must be the id of a log line");
        return;
    }
    LogBookmark b;
    try {
        b = svc_.create_bookmark(user_id, log_id, note);
    } catch (const NotFoundError& e) {
        refuse(drogon::k404NotFound, e.what());
        return;
    } catch (const ConflictError& e) {
        refuse(drogon::k409Conflict, e.what());
        return;
    }
    Json::Value v;
    v["id"]         = b.id;
    v["log_id"]     = b.log_id;
    v["note"]       = b.note;
    v["created_at"] = b.created_at;
    auto resp = drogon::HttpResponse::newHttpJsonResponse(v);
    resp->setStatusCode(drogon::k201Created);
    cb(resp);
}

void LogsController::delete_bookmark(const drogon::HttpRequestPtr& req,
                                      std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                                      std::string id) {
    svc_.remove_bookmark(id, req->getAttributes()->get<std::string>("user_id"));
    Json::Value resp; resp["ok"] = true;
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}

void LogsController::list_views(const drogon::HttpRequestPtr& req,
                                 std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    auto items = svc_.list_views(user_id);
    Json::Value arr{Json::arrayValue};
    for (const auto& v : items) {
        Json::Value o;
        o["id"]           = v.id;
        o["name"]         = v.name;
        o["filters_json"] = v.filters_json;
        o["created_at"]   = v.created_at;
        arr.append(o);
    }
    Json::Value resp;
    resp["views"] = arr;
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}

void LogsController::create_view(const drogon::HttpRequestPtr& req,
                                  std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    auto body  = req->getJsonObject();
    std::string name         = body ? (*body)["name"].asString()         : "";
    std::string filters_json = body ? (*body)["filters_json"].asString() : "{}";
    auto sv = svc_.create_view(user_id, name, filters_json);
    Json::Value o;
    o["id"]           = sv.id;
    o["name"]         = sv.name;
    o["filters_json"] = sv.filters_json;
    o["created_at"]   = sv.created_at;
    auto resp = drogon::HttpResponse::newHttpJsonResponse(o);
    resp->setStatusCode(drogon::k201Created);
    cb(resp);
}

}  // namespace zion::rest
