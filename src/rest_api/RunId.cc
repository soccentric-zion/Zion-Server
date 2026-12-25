#include "rest_api/RunId.h"

#include "util/Errors.h"
#include "util/Uuid.h"

#include <json/json.h>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

namespace zion::rest {

drogon::HttpResponsePtr check_run_id(const drogon::HttpRequestPtr& req, RunService& runs) {
    std::string path = req->path();
    std::transform(path.begin(), path.end(), path.begin(),
                   [](unsigned char c) { return std::tolower(c); });  // as routing does
    const std::string prefix = "/api/v1/runs/";
    if (path.rfind(prefix, 0) != 0) return nullptr;

    std::vector<std::string> parts;
    std::istringstream rest{path.substr(prefix.size())};
    for (std::string part; std::getline(rest, part, '/');) parts.push_back(part);
    std::vector<std::string> ids;
    if (!parts.empty()) ids.push_back(parts[0]);
    if (parts.size() > 2 && parts[1] == "compare") ids.push_back(parts[2]);

    for (const auto& id : ids) {
        try {
            if (!util::is_valid_uuid(id)) throw NotFoundError("run " + id);
            runs.get_run(id);
        } catch (const NotFoundError& e) {
            Json::Value body;
            body["error"] = e.what();
            auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
            resp->setStatusCode(drogon::k404NotFound);
            return resp;
        }
    }
    return nullptr;
}

void require_run(RunService& runs) {
    drogon::app().registerPreHandlingAdvice(
        [&runs](const drogon::HttpRequestPtr& req, drogon::AdviceCallback&& refuse,
                drogon::AdviceChainCallback&& go_on) {
            if (auto resp = check_run_id(req, runs)) {
                refuse(resp);
            } else {
                go_on();
            }
        });
}

}  // namespace zion::rest
