#include "rest_api/controllers/RunsController.h"
#include "orchestration/RunSpec.h"
#include "repositories/ResultRepository.h"
#include "rest_api/Dto.h"
#include "rest_api/RunStream.h"
#include "util/Errors.h"
#include "util/ModeName.h"
#include "util/ResultConvert.h"
#include "util/Uuid.h"
#include <drogon/HttpResponse.h>
#include <drogon/utils/Utilities.h>
#include <json/json.h>
#include <map>
#include <sstream>
#include <memory>

namespace zion::rest {

// Accepts a mode name or its ExecutionMode number; single_shot if left out.
static std::string normalize_mode(const std::string& raw) {
    if (raw.empty()) return "single_shot";
    if (raw.size() == 1 && raw[0] >= '1' && raw[0] <= '4')
        return util::mode_name(raw[0] - '0');
    return raw;
}


// ── Helpers ───────────────────────────────────────────────────────────────────

// Escape a CSV field (quote if contains comma/quote/newline).
static std::string csv_field(const std::string& s) {
    if (s.find_first_of(",\"\n\r") == std::string::npos) return s;
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += '"';
        out += c;
    }
    out += '"';
    return out;
}

// Flatten a result row into CSV columns per the frozen column order:
// run_id, module_id, test_id, name, sequence, timestamp, duration_ns,
// status, severity, error_message, reason_json, metrics_json, monitoring_json, event_json
// Subtests add a leading parent_result_id column.
static void append_csv_rows(std::ostringstream& out, const Result& r,
                              const std::string& parent_id = "") {
    if (!parent_id.empty()) {
        out << csv_field(parent_id) << ",";
    }
    out << csv_field(r.run_id)       << ","
        << csv_field(r.module_id)    << ","
        << csv_field(r.test_id)      << ","
        << csv_field(r.test_name)    << ","
        << r.sequence                << ","
        << csv_field(r.timestamp)    << ","
        << r.duration_ns             << ","
        << util::status_to_string(r.status)   << ","
        << util::severity_to_string(r.severity) << ","
        << csv_field(r.error_message)           << ","
        << csv_field(r.reason_json)             << ","
        << csv_field(r.metrics_json)            << ","
        << csv_field(r.monitoring_json)         << ","
        << csv_field(r.event_json)              << "\n";

    for (const auto& sub : r.subtests) {
        append_csv_rows(out, sub, r.id);
    }
}

static drogon::HttpResponsePtr error_response(drogon::HttpStatusCode code,
                                              const std::string& message) {
    Json::Value body;
    body["error"] = message;
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(code);
    return resp;
}

// ── Controller methods ────────────────────────────────────────────────────────

RunsController::RunsController(RunService& svc, ConfigService& configs,
                               ModuleService& modules,
                               orchestration::BoardService& board)
    : svc_(svc), configs_(configs), modules_(modules), board_(board) {}

void RunsController::list(const drogon::HttpRequestPtr& req,
                           std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    RunFilter f;
    f.status = req->getParameter("status");
    f.mode   = req->getParameter("mode");
    auto lim = req->getParameter("limit");
    auto off = req->getParameter("offset");
    if (!lim.empty()) f.limit  = std::stoi(lim);
    if (!off.empty()) f.offset = std::stoi(off);
    auto runs = svc_.list_runs(f);
    Json::Value arr{Json::arrayValue};
    for (const auto& r : runs) arr.append(run_to_json(r));
    Json::Value resp;
    resp["runs"]  = arr;
    resp["total"] = static_cast<int>(runs.size());
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}

void RunsController::create(const drogon::HttpRequestPtr& req,
                              std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    auto body = req->getJsonObject();
    const Json::Value in = body ? *body : Json::Value{Json::objectValue};
    const std::string config_id = in["config_id"].asString();
    const std::string user_id   = req->getAttributes()->get<std::string>("user_id");
    try {
        if (!util::is_valid_uuid(config_id)) throw ValidationError("config_id is required");
        const auto config = configs_.get(config_id);
        const std::string mode = in["mode"].asString().empty()
                                     ? config.mode
                                     : normalize_mode(in["mode"].asString());
        const auto spec =
            orchestration::build_run_spec(config, mode, modules_.registry());
        const std::string name =
            in["name"].asString().empty() ? config.name : in["name"].asString();
        const auto run = board_.start_run(spec, name, user_id);
        auto resp = drogon::HttpResponse::newHttpJsonResponse(run_to_json(run));
        resp->setStatusCode(drogon::k201Created);
        cb(resp);
    } catch (const NotFoundError& e) {
        cb(error_response(drogon::k404NotFound, e.what()));
    } catch (const ValidationError& e) {
        cb(error_response(drogon::k422UnprocessableEntity, e.what()));
    } catch (const ConflictError& e) {
        cb(error_response(drogon::k409Conflict, e.what()));
    }
}

void RunsController::get(const drogon::HttpRequestPtr& /*req*/,
                          std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                          std::string id) {
    try {
        auto run = svc_.get_run(id);
        cb(drogon::HttpResponse::newHttpJsonResponse(run_to_json(run)));
    } catch (const NotFoundError& e) {
        Json::Value err; err["error"] = e.what();
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(drogon::k404NotFound);
        cb(resp);
    }
}

void RunsController::cancel(const drogon::HttpRequestPtr& req,
                              std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                              std::string id) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    try {
        board_.cancel_run(id, user_id);
        Json::Value resp; resp["ok"] = true;
        cb(drogon::HttpResponse::newHttpJsonResponse(resp));
    } catch (const NotFoundError& e) {
        cb(error_response(drogon::k404NotFound, e.what()));
    } catch (const ConflictError& e) {
        cb(error_response(drogon::k409Conflict, e.what()));
    }
}

void RunsController::pause(const drogon::HttpRequestPtr& req,
                            std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                            std::string id) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    try {
        board_.pause_run(id, user_id);
        Json::Value resp; resp["ok"] = true;
        cb(drogon::HttpResponse::newHttpJsonResponse(resp));
    } catch (const NotFoundError& e) {
        cb(error_response(drogon::k404NotFound, e.what()));
    } catch (const ConflictError& e) {
        cb(error_response(drogon::k409Conflict, e.what()));
    }
}

void RunsController::resume(const drogon::HttpRequestPtr& req,
                             std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                             std::string id) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    try {
        board_.resume_run(id, user_id);
        Json::Value resp; resp["ok"] = true;
        cb(drogon::HttpResponse::newHttpJsonResponse(resp));
    } catch (const NotFoundError& e) {
        cb(error_response(drogon::k404NotFound, e.what()));
    } catch (const ConflictError& e) {
        cb(error_response(drogon::k409Conflict, e.what()));
    }
}

void RunsController::results(const drogon::HttpRequestPtr& req,
                              std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                              std::string id) {
    ResultFilter f;
    f.run_id          = id;
    f.top_level_only  = true;  // subtests fetched separately via /subtests endpoint.
    if (auto v = req->getOptionalParameter<std::string>("module_id")) f.module_id = *v;
    if (auto v = req->getOptionalParameter<std::string>("test_id"))   f.test_id   = *v;
    if (auto v = req->getOptionalParameter<std::string>("since"))     f.since     = *v;
    if (auto v = req->getOptionalParameter<std::string>("until"))     f.until     = *v;
    if (auto v = req->getOptionalParameter<int>("limit"))             f.limit     = *v;
    if (auto v = req->getOptionalParameter<int>("offset"))            f.offset    = *v;
    f.newest_first = req->getParameter("order") == "desc";

    // Parse status filter (comma-separated uppercase strings e.g. "PASS,FAIL").
    if (auto v = req->getOptionalParameter<std::string>("status")) {
        std::istringstream ss(*v);
        std::string tok;
        while (std::getline(ss, tok, ',')) {
            int16_t s = util::string_to_status(tok);
            if (s > 0) f.statuses.push_back(s);
        }
    }
    // Parse severity filter.
    if (auto v = req->getOptionalParameter<std::string>("severity")) {
        std::istringstream ss(*v);
        std::string tok;
        while (std::getline(ss, tok, ',')) {
            int16_t sev = util::string_to_severity(tok);
            if (sev > 0) f.severities.push_back(sev);
        }
    }

    auto rows = svc_.get_results(f);

    Json::Value arr(Json::arrayValue);
    for (const auto& r : rows) arr.append(result_to_json(r));

    Json::Value resp;
    resp["results"] = arr;
    resp["total"]   = static_cast<int>(rows.size());
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}



void RunsController::stream(const drogon::HttpRequestPtr& /*req*/,
                             std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                             std::string id) {
    try {
        if (!util::is_valid_uuid(id)) throw NotFoundError("run " + id);
        svc_.get_run(id);
    } catch (const NotFoundError& e) {
        cb(error_response(drogon::k404NotFound, e.what()));
        return;
    }
    cb(stream_run(svc_, id));
}

void RunsController::remove(const drogon::HttpRequestPtr& req,
                             std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                             std::string id) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    try {
        try {
            board_.cancel_run(id, user_id);  // the board must not run on
        } catch (const ConflictError&) {
        }
        svc_.delete_run(id, user_id);
        Json::Value resp; resp["ok"] = true;
        cb(drogon::HttpResponse::newHttpJsonResponse(resp));
    } catch (const NotFoundError& e) {
        Json::Value err; err["error"] = e.what();
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(drogon::k404NotFound);
        cb(resp);
    }
}

void RunsController::baseline(const drogon::HttpRequestPtr& req,
                               std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                               std::string id) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    try {
        svc_.set_baseline(id, user_id);
        Json::Value resp; resp["ok"] = true;
        cb(drogon::HttpResponse::newHttpJsonResponse(resp));
    } catch (const NotFoundError& e) {
        Json::Value err; err["error"] = e.what();
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(drogon::k404NotFound);
        cb(resp);
    }
}

void RunsController::rerun(const drogon::HttpRequestPtr& req,
                            std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                            std::string id) {
    std::string user_id = req->getAttributes()->get<std::string>("user_id");
    try {
        const auto original = svc_.get_run(id);
        Json::Value spec;
        std::string errs;
        std::istringstream snapshot(original.test_config_snapshot_json);
        if (!Json::parseFromStream(Json::CharReaderBuilder{}, snapshot, &spec, &errs) ||
            spec["modules"].empty()) {
            throw ValidationError("this run has no test selection to run again");
        }
        auto new_run = board_.start_run(spec, "Rerun of " + original.name, user_id);
        auto resp = drogon::HttpResponse::newHttpJsonResponse(run_to_json(new_run));
        resp->setStatusCode(drogon::k201Created);
        cb(resp);
    } catch (const NotFoundError& e) {
        cb(error_response(drogon::k404NotFound, e.what()));
    } catch (const ValidationError& e) {
        cb(error_response(drogon::k422UnprocessableEntity, e.what()));
    } catch (const ConflictError& e) {
        cb(error_response(drogon::k409Conflict, e.what()));
    }
}

void RunsController::export_run(const drogon::HttpRequestPtr& req,
                                 std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                                 std::string id) {
    std::string fmt = req->getParameter("format");
    if (fmt.empty()) fmt = "json";

    ResultFilter f;
    f.run_id         = id;
    f.top_level_only = false;  // Include subtests in exports.
    f.limit          = 10000;
    auto rows = svc_.get_results(f);

    auto resp = drogon::HttpResponse::newHttpResponse();
    if (fmt == "csv") {
        std::ostringstream csv;
        // Header — parent_result_id is prepended only for subtest rows; top-level have it empty.
        csv << "parent_result_id,"
               "run_id,module_id,test_id,name,sequence,timestamp,duration_ns,"
               "status,severity,error_message,reason_json,metrics_json,monitoring_json,event_json\n";
        for (const auto& r : rows) {
            append_csv_rows(csv, r);
        }
        resp->setContentTypeString("text/csv");
        resp->addHeader("Content-Disposition", "attachment; filename=\"run-" + id + ".csv\"");
        resp->setBody(csv.str());
    } else {
        // NDJSON export.
        std::ostringstream ndjson;
        for (const auto& r : rows) {
            Json::FastWriter fw;
            std::string line = fw.write(result_to_json(r));
            if (!line.empty() && line.back() == '\n') line.pop_back();
            ndjson << line << "\n";
        }
        resp->setContentTypeString("application/x-ndjson");
        resp->addHeader("Content-Disposition", "attachment; filename=\"run-" + id + ".ndjson\"");
        resp->setBody(ndjson.str());
    }
    cb(resp);
}

void RunsController::report(const drogon::HttpRequestPtr& req,
                             std::function<void(const drogon::HttpResponsePtr&)>&& cb,
                             std::string id) {
    std::string fmt = req->getParameter("format");
    if (fmt.empty()) fmt = "html";

    try {
        auto run  = svc_.get_run(id);
        ResultFilter f;
        f.run_id         = id;
        f.top_level_only = true;
        f.limit          = 10000;
        auto rows = svc_.get_results(f);

        // Build pass/fail counts per module using numeric status codes.
        // PASS=1, all others count as failures for the report summary.
        std::map<std::string, int> pass_count, fail_count;
        for (const auto& r : rows) {
            if (r.status == 1) pass_count[r.module_id]++;
            else               fail_count[r.module_id]++;
        }

        std::ostringstream html;
        html << "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
             << "<title>Zion Report — " << run.name << "</title>"
             << "<style>body{font-family:sans-serif;margin:2rem}table{border-collapse:collapse;width:100%}"
             << "th,td{border:1px solid #ccc;padding:.5rem .75rem;text-align:left}"
             << "th{background:#f5f5f5}.pass{color:#16a34a}.fail{color:#dc2626}</style></head><body>"
             << "<h1>Zion Run Report</h1>"
             << "<table><tr><th>Field</th><th>Value</th></tr>"
             << "<tr><td>Run ID</td><td>" << run.id << "</td></tr>"
             << "<tr><td>Name</td><td>" << run.name << "</td></tr>"
             << "<tr><td>Mode</td><td>" << run.mode << "</td></tr>"
             << "<tr><td>Status</td><td>" << run.status << "</td></tr>"
             << "<tr><td>Started</td><td>" << run.started_at << "</td></tr>"
             << "<tr><td>Ended</td><td>" << run.ended_at << "</td></tr>"
             << "</table><h2>Module Results</h2>"
             << "<table><tr><th>Module</th><th>Pass</th><th>Fail</th></tr>";
        for (const auto& [mod, pc] : pass_count) {
            int fc = fail_count.count(mod) ? fail_count.at(mod) : 0;
            html << "<tr><td>" << mod << "</td>"
                 << "<td class=\"pass\">" << pc << "</td>"
                 << "<td class=\"" << (fc > 0 ? "fail" : "pass") << "\">" << fc << "</td></tr>";
        }
        for (const auto& [mod, fc] : fail_count) {
            if (!pass_count.count(mod)) {
                html << "<tr><td>" << mod << "</td><td class=\"pass\">0</td>"
                     << "<td class=\"fail\">" << fc << "</td></tr>";
            }
        }
        html << "</table></body></html>";

        auto resp = drogon::HttpResponse::newHttpResponse();
        resp->setContentTypeString("text/html; charset=utf-8");
        resp->addHeader("Content-Disposition",
                        "attachment; filename=\"report-" + id + ".html\"");
        resp->setBody(html.str());
        cb(resp);
    } catch (const NotFoundError& e) {
        Json::Value err; err["error"] = e.what();
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(drogon::k404NotFound);
        cb(resp);
    }
}

}  // namespace zion::rest
