#include "rest_api/RunStream.h"

#include "rest_api/Dto.h"

#include <drogon/drogon.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <sstream>

namespace zion::rest {

namespace {
// A long run has more results than a page can show; the newest are replayed.
constexpr int kReplayLimit = 1000;

bool is_over(const std::string& status) {
    return status == "completed" || status == "failed" || status == "cancelled";
}

Json::Value module_ids(const Run& run) {
    Json::Value ids{Json::arrayValue};
    Json::Value spec;
    std::string errors;
    std::istringstream in{run.test_config_snapshot_json};
    if (Json::parseFromStream(Json::CharReaderBuilder{}, in, &spec, &errors) &&
        spec.isObject()) {
        for (const auto& module : spec["modules"]) ids.append(module["module_id"]);
    }
    return ids;
}
}  // namespace

RunStream::RunStream(RunService& runs, Sink sink) : runs_(runs), sink_(std::move(sink)) {}

RunStream::~RunStream() {
    unsubscribe();
}

// Never call this with mutex_ held, or from a subscriber callback.
void RunStream::unsubscribe() {
    if (subscription_ == 0) return;
    runs_.unsubscribe_results(subscription_);
    subscription_ = 0;
}

std::shared_ptr<RunStream> RunStream::open(RunService& runs, const std::string& run_id,
                                           Sink sink) {
    std::shared_ptr<RunStream> self{new RunStream{runs, std::move(sink)}};
    std::weak_ptr<RunStream> weak = self;
    // Held until the replay is out, so that live events follow it.
    std::lock_guard lock{self->mutex_};
    // Subscribed first: nothing that happens during the replay is lost.
    self->subscription_ = runs.subscribe_results(
        run_id,
        [weak](const Result& r) {
            if (auto s = weak.lock()) {
                std::lock_guard held{s->mutex_};
                s->send_result(r);
            }
        },
        [weak](const Run& run) {
            if (auto s = weak.lock()) {
                std::lock_guard held{s->mutex_};
                s->send_run(run);
            }
        });

    const Run run = runs.get_run(run_id);
    Json::Value start;
    start["type"] = "run.start";
    start["run"] = run_to_json(run);
    start["modules"] = module_ids(run);
    self->send(start);

    ResultFilter filter;
    filter.run_id = run_id;
    filter.limit = kReplayLimit;
    filter.offset = static_cast<int>(
        std::max<int64_t>(0, runs.count_results(run_id) - kReplayLimit));
    for (const auto& r : runs.get_results(filter)) self->send_result(r);

    if (is_over(run.status)) self->send_run(run);
    return self;
}

bool RunStream::ping() {
    {
        std::lock_guard lock{mutex_};
        write(": keepalive\n\n");
        if (!gone_) return true;
    }
    // Unsubscribed here, so the destructor cannot run into a broadcast that is
    // still holding the last reference.
    unsubscribe();
    return false;
}

void RunStream::send_run(const Run& run) {
    Json::Value event;
    event["run"] = run_to_json(run);
    if (is_over(run.status)) {
        if (completed_) return;
        completed_ = true;
        event["type"] = "run.complete";
        event["total"] = static_cast<Json::Int64>(runs_.count_results(run.id));
    } else {
        event["type"] = "run.start";
        event["modules"] = module_ids(run);
    }
    send(event);
}

void RunStream::send_result(const Result& r) {
    Json::Value event = result_to_json(r);
    event["type"] = "result";
    send(event);
}

void RunStream::send(const Json::Value& event) {
    Json::StreamWriterBuilder builder;
    builder["indentation"] = "";
    write("data: " + Json::writeString(builder, event) + "\n\n");
}

void RunStream::write(const std::string& text) {
    if (!gone_ && !sink_(text)) gone_ = true;
}

drogon::HttpResponsePtr stream_run(RunService& runs, const std::string& run_id) {
    auto resp = drogon::HttpResponse::newAsyncStreamResponse(
        [&runs, run_id](drogon::ResponseStreamPtr out) {
            std::shared_ptr<drogon::ResponseStream> writer{std::move(out)};
            try {
                auto stream = RunStream::open(runs, run_id, [writer](const std::string& text) {
                    return writer->send(text);
                });
                // The timer owns the stream until the viewer has gone.
                auto* loop = drogon::app().getLoop();
                auto timer = std::make_shared<trantor::TimerId>();
                *timer = loop->runEvery(15.0, [stream, loop, timer] {
                    if (!stream->ping()) loop->invalidateTimer(*timer);
                });
            } catch (const std::exception& e) {
                spdlog::warn("stream: run_id={}: {}", run_id, e.what());
            }
        });
    resp->setContentTypeString("text/event-stream");
    resp->addHeader("Cache-Control", "no-cache");
    return resp;
}

}  // namespace zion::rest
