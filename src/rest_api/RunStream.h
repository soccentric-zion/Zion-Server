#pragma once
// rest_api/RunStream.h — the live stream of one run. The events are described
// in docs/api-contract.md.

#include "services/RunService.h"

#include <drogon/HttpResponse.h>

#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace zion::rest {

class RunStream : public std::enable_shared_from_this<RunStream> {
public:
    // Writes to the viewer; false once the viewer is gone.
    using Sink = std::function<bool(const std::string&)>;

    // Sends what the run has so far, then follows it. The run must exist.
    static std::shared_ptr<RunStream> open(RunService& runs, const std::string& run_id,
                                           Sink sink);
    ~RunStream();

    // Sends a comment line; false once the viewer is gone.
    bool ping();

private:
    RunStream(RunService& runs, Sink sink);

    void unsubscribe();
    void send_run(const Run& run);       // run.start or run.complete
    void send_result(const Result& r);
    void send(const Json::Value& event);
    void write(const std::string& text);

    RunService& runs_;
    Sink        sink_;
    std::mutex  mutex_;
    uint64_t    subscription_ = 0;
    bool        gone_ = false;
    bool        completed_ = false;  // run.complete was sent
};

// The HTTP response that carries a RunStream.
drogon::HttpResponsePtr stream_run(RunService& runs, const std::string& run_id);

}  // namespace zion::rest
