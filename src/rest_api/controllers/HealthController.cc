#include "rest_api/controllers/HealthController.h"
#include <drogon/HttpResponse.h>
#include <json/json.h>
#include "version.hpp"

namespace zion::rest {

void HealthController::get(const drogon::HttpRequestPtr& /*req*/,
                            std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    Json::Value resp;
    resp["status"]  = "ok";
    resp["version"] = ZION_SERVER_VERSION;
    cb(drogon::HttpResponse::newHttpJsonResponse(resp));
}


void HealthController::openapi(const drogon::HttpRequestPtr& /*req*/,
                                std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    // Static OpenAPI 3.1 document describing all Zion REST endpoints.
    // This is a trimmed-but-comprehensive spec; extend as new controllers are added.
    static const std::string kSpecTpl = R"openapi({
  "openapi": "3.1.0",
  "info": {
    "title": "Zion IV&V Server API",
    "version": "@VERSION@",
    "description": "REST API for the Zion Independent Validation & Verification server."
  },
  "servers": [{ "url": "/api/v1" }],
  "paths": {
    "/health":           { "get": { "summary": "Health check", "operationId": "getHealth", "responses": { "200": { "description": "OK" } } } },
    "/openapi.json":     { "get": { "summary": "OpenAPI spec", "operationId": "getOpenApi", "responses": { "200": { "description": "This document" } } } },
    "/auth/login":       { "post": { "summary": "Login", "operationId": "login", "responses": { "200": { "description": "A bearer token, needed by every other path" } } } },
    "/auth/logout":      { "post": { "summary": "Logout", "operationId": "logout", "responses": { "204": { "description": "Logged out" } } } },
    "/auth/me":          { "get":  { "summary": "Current user", "operationId": "me", "responses": { "200": { "description": "User object" } } } },
    "/auth/password":    { "patch": { "summary": "Change password", "operationId": "changePassword", "responses": { "204": { "description": "Password updated" } } } },
    "/auth/tokens":      { "get":  { "summary": "List API tokens", "operationId": "listTokens", "responses": { "200": { "description": "Token list" } } },
                           "post": { "summary": "Create API token", "operationId": "createToken", "responses": { "201": { "description": "Token created" } } } },
    "/auth/tokens/{id}": { "delete": { "summary": "Revoke token", "operationId": "revokeToken", "responses": { "204": { "description": "Revoked" } } } },
    "/target":           { "post": {"summary": "Register board", "operationId": "createBoard", "requestBody": {"required": false, "content": {"application/json": {"schema": {"type": "object", "properties": {"name": {"type": "string"}, "hostname": {"type": "string"}, "model": {"type": "string"}, "os_version": {"type": "string"}, "hal_version": {"type": "string"}, "client_version": {"type": "string"}}}}}}, "responses": {"201": {"description": "Registered", "content": {"application/json": {"schema": {"type": "object", "properties": {"id": {"type": "string"}, "name": {"type": "string"}, "hostname": {"type": "string"}, "model": {"type": "string"}, "status": {"type": "string"}, "first_seen": {"type": "string"}, "last_seen": {"type": "string"}, "os_version": {"type": "string"}, "hal_version": {"type": "string"}, "client_version": {"type": "string"}}}}}}, "409": {"description": "A board is already registered", "content": {"application/json": {"schema": {"type": "object", "properties": {"error": {"type": "string"}}}}}}}},
                           "get":  { "summary": "Board info", "operationId": "getBoard", "responses": { "200": { "description": "Board object" } } },
                           "put":  { "summary": "Change the board details", "operationId": "registerBoard", "responses": { "200": { "description": "Updated; fields left out keep their value" }, "404": { "description": "No board is registered" } } },
                           "delete": { "summary": "Delete board", "operationId": "deleteBoard", "responses": { "204": { "description": "Deleted" } } } },
    "/runs":             { "get":  { "summary": "List runs", "operationId": "listRuns", "responses": { "200": { "description": "Run list" } } },
                           "post": { "summary": "Create run", "operationId": "createRun", "responses": { "201": { "description": "Run created" } } } },
    "/runs/{id}":        { "get":    { "summary": "Get run", "operationId": "getRun", "responses": { "200": { "description": "Run object" } } },
                           "delete": { "summary": "Delete run", "operationId": "deleteRun", "responses": { "204": { "description": "Deleted" } } } },
    "/runs/{id}/cancel":   { "post": { "summary": "Cancel run", "operationId": "cancelRun", "responses": { "200": { "description": "Cancelled" } } } },
    "/runs/{id}/pause":    { "post": { "summary": "Pause run", "operationId": "pauseRun", "responses": { "200": { "description": "Paused" } } } },
    "/runs/{id}/resume":   { "post": { "summary": "Resume run", "operationId": "resumeRun", "responses": { "200": { "description": "Resumed" } } } },
    "/runs/{id}/baseline": { "post": { "summary": "Set as baseline", "operationId": "baselineRun", "responses": { "200": { "description": "Set" } } } },
    "/runs/{id}/rerun":    { "post": { "summary": "Re-run", "operationId": "rerun", "responses": { "201": { "description": "New run created" } } } },
    "/runs/{id}/results":  { "get": { "summary": "List results", "operationId": "listResults", "responses": { "200": { "description": "Result list" } } } },
    "/runs/{id}/stream":   { "get": { "summary": "SSE stream of a run", "operationId": "runStream", "responses": { "200": { "description": "text/event-stream" } } } },
    "/runs/{id}/export":   { "get": { "summary": "Export run CSV/JSON", "operationId": "exportRun", "responses": { "200": { "description": "Export file" } } } },
    "/runs/{id}/report":   { "get": { "summary": "HTML report", "operationId": "runReport", "responses": { "200": { "description": "text/html" } } } },
    "/logs":               { "get": { "summary": "Global log list", "operationId": "globalLogs", "responses": { "200": { "description": "Log entries" } } } },
    "/logs/search":        { "get": { "summary": "Search logs", "operationId": "searchLogs", "responses": { "200": { "description": "Log entries" } } } },
    "/logs/bookmarks":     { "get":  { "summary": "List bookmarks", "operationId": "listBookmarks", "responses": { "200": { "description": "Bookmarks" } } },
                             "post": { "summary": "Create bookmark", "operationId": "createBookmark", "responses": { "201": { "description": "Created" } } } },
    "/logs/bookmarks/{id}": { "delete": { "summary": "Delete bookmark", "operationId": "deleteBookmark", "responses": { "204": { "description": "Deleted" } } } },
    "/logs/views":          { "get":  { "summary": "List saved views", "operationId": "listViews", "responses": { "200": { "description": "Views" } } },
                              "post": { "summary": "Create view", "operationId": "createView", "responses": { "201": { "description": "Created" } } } },
    "/runs/{id}/logs":     { "get": { "summary": "Run logs", "operationId": "runLogs", "responses": { "200": { "description": "Log entries" } } } },
    "/modules":            { "get": { "summary": "List modules", "operationId": "listModules", "responses": { "200": { "description": "Module list" } } } },
    "/modules/{id}":       { "get": { "summary": "Get module", "operationId": "getModule", "responses": { "200": { "description": "Module object" } } } },
    "/configs":            { "get":  { "summary": "List configs", "operationId": "listConfigs", "responses": { "200": { "description": "Config list" } } },
                             "post": { "summary": "Create config", "operationId": "createConfig", "responses": { "201": { "description": "Created" } } } },
    "/configs/{id}":       { "get":    { "summary": "Get config", "operationId": "getConfig", "responses": { "200": { "description": "Config object" } } },
                             "put":    { "summary": "Update config", "operationId": "updateConfig", "responses": { "200": { "description": "Updated" } } },
                             "delete": { "summary": "Delete config", "operationId": "deleteConfig", "responses": { "204": { "description": "Deleted" } } } },
    "/schedules":          { "get":  { "summary": "List schedules", "operationId": "listSchedules", "responses": { "200": { "description": "Schedules" } } },
                             "post": { "summary": "Create schedule", "operationId": "createSchedule", "responses": { "201": { "description": "Created" } } } },
    "/schedules/{id}":     { "get":    { "summary": "Get schedule", "operationId": "getSchedule", "responses": { "200": { "description": "Schedule" } } },
                             "put":    { "summary": "Update schedule", "operationId": "updateSchedule", "responses": { "200": { "description": "Updated" } } },
                             "delete": { "summary": "Delete schedule", "operationId": "deleteSchedule", "responses": { "204": { "description": "Deleted" } } } },
    "/schedules/{id}/enable":  { "post": { "summary": "Enable schedule", "operationId": "enableSchedule", "responses": { "200": { "description": "Enabled" } } } },
    "/schedules/{id}/disable": { "post": { "summary": "Disable schedule", "operationId": "disableSchedule", "responses": { "200": { "description": "Disabled" } } } },
    "/templates":          { "get":  { "summary": "List templates", "operationId": "listTemplates", "responses": { "200": { "description": "Templates" } } },
                             "post": { "summary": "Create template", "operationId": "createTemplate", "responses": { "201": { "description": "Created" } } } },
    "/templates/{id}":     { "get":    { "summary": "Get template", "operationId": "getTemplate", "responses": { "200": { "description": "Template" } } },
                             "put":    { "summary": "Update template", "operationId": "updateTemplate", "responses": { "200": { "description": "Updated" } } },
                             "delete": { "summary": "Delete template", "operationId": "deleteTemplate", "responses": { "204": { "description": "Deleted" } } } },
    "/templates/{id}/archive":     { "post": { "summary": "Archive template", "operationId": "archiveTemplate", "responses": { "200": { "description": "Archived" } } } },
    "/templates/{id}/instantiate": { "post": { "summary": "Instantiate template into config", "operationId": "instantiateTemplate", "responses": { "201": { "description": "Config created" } } } },
    "/alerts":             { "get":  { "summary": "List alert rules", "operationId": "listAlerts", "responses": { "200": { "description": "Alert rules" } } },
                             "post": { "summary": "Create alert rule", "operationId": "createAlert", "responses": { "201": { "description": "Created" } } } },
    "/alerts/{id}":        { "get":    { "summary": "Get alert rule", "operationId": "getAlert", "responses": { "200": { "description": "Alert rule" } } },
                             "put":    { "summary": "Update alert rule", "operationId": "updateAlert", "responses": { "200": { "description": "Updated" } } },
                             "delete": { "summary": "Delete alert rule", "operationId": "deleteAlert", "responses": { "204": { "description": "Deleted" } } } },
    "/notifications":      { "get": { "summary": "List notifications", "operationId": "listNotifications", "responses": { "200": { "description": "Notifications" } } } },
    "/notifications/{id}/read": { "post": { "summary": "Mark read", "operationId": "markRead", "responses": { "200": { "description": "Marked" } } } },
    "/target/heartbeat": {"post": {"summary": "Keep the registered board online", "operationId": "boardHeartbeat", "requestBody": {"required": false, "content": {"application/json": {"schema": {"type": "object", "properties": {"os_version": {"type": "string"}, "hal_version": {"type": "string"}, "client_version": {"type": "string"}, "hostname": {"type": "string"}}}}}}, "responses": {"200": {"description": "Done", "content": {"application/json": {"schema": {"type": "object", "properties": {"ok": {"type": "boolean"}}}}}}}}},
    "/modules/{id}/trend": {"get": {"summary": "Values of one metric over time", "operationId": "moduleTrend", "parameters": [{"name": "id", "in": "path", "required": true, "schema": {"type": "string"}}, {"name": "test_id", "in": "query", "required": true, "schema": {"type": "string"}}, {"name": "field", "in": "query", "required": true, "schema": {"type": "string"}, "description": "name of a numeric metric"}, {"name": "from", "in": "query", "required": true, "schema": {"type": "string", "format": "date-time"}, "description": "earliest time"}, {"name": "to", "in": "query", "required": true, "schema": {"type": "string", "format": "date-time"}, "description": "latest time"}], "responses": {"200": {"description": "Points, oldest first", "content": {"application/json": {"schema": {"type": "object", "properties": {"module_id": {"type": "string"}, "test_id": {"type": "string"}, "field": {"type": "string"}, "trend": {"type": "array", "items": {"type": "object", "properties": {"timestamp": {"type": "string"}, "value": {"type": "number"}}}}}}}}}, "400": {"description": "field, from or to is missing", "content": {"application/json": {"schema": {"type": "object", "properties": {"error": {"type": "string"}}}}}}}}},
    "/modules/{id}/distribution": {"get": {"summary": "Values of one metric in the given runs", "operationId": "moduleDistribution", "parameters": [{"name": "id", "in": "path", "required": true, "schema": {"type": "string"}}, {"name": "test_id", "in": "query", "required": true, "schema": {"type": "string"}}, {"name": "field", "in": "query", "required": true, "schema": {"type": "string"}, "description": "name of a numeric metric"}, {"name": "run_ids", "in": "query", "required": false, "schema": {"type": "string"}, "description": "run ids separated by commas"}], "responses": {"200": {"description": "Values, oldest first; empty without run_ids", "content": {"application/json": {"schema": {"type": "object", "properties": {"module_id": {"type": "string"}, "test_id": {"type": "string"}, "field": {"type": "string"}, "distribution": {"type": "array", "items": {"type": "number"}}}}}}}, "400": {"description": "field is missing, or run_ids holds something that is not a run id", "content": {"application/json": {"schema": {"type": "object", "properties": {"error": {"type": "string"}}}}}}}}},
    "/runs/{a}/compare/{b}": {"get": {"summary": "Compare the results of two runs", "operationId": "compareRuns", "parameters": [{"name": "a", "in": "path", "required": true, "schema": {"type": "string"}}, {"name": "b", "in": "path", "required": true, "schema": {"type": "string"}}, {"name": "drift_pct", "in": "query", "required": false, "schema": {"type": "number", "default": 5}, "description": "change of a metric, in percent, that counts as drifted"}], "responses": {"200": {"description": "One entry per module and test", "content": {"application/json": {"schema": {"type": "object", "properties": {"run_a": {"type": "string"}, "run_b": {"type": "string"}, "entries": {"type": "array", "items": {"type": "object", "properties": {"module_id": {"type": "string"}, "test_id": {"type": "string"}, "classification": {"type": "string", "enum": ["appeared", "disappeared", "regressed", "improved", "drifted", "unchanged"]}, "run_a_status": {"type": ["integer", "null"]}, "run_b_status": {"type": ["integer", "null"]}}}}}}}}}, "400": {"description": "drift_pct is not a number of zero or more", "content": {"application/json": {"schema": {"type": "object", "properties": {"error": {"type": "string"}}}}}}, "404": {"description": "No such run", "content": {"application/json": {"schema": {"type": "object", "properties": {"error": {"type": "string"}}}}}}}}},
    "/runs/{id}/logs/tail": {"get": {"summary": "SSE stream of new log lines of a run", "operationId": "tailRunLogs", "parameters": [{"name": "id", "in": "path", "required": true, "schema": {"type": "string"}}, {"name": "access_token", "in": "query", "required": false, "schema": {"type": "string"}, "description": "token, for clients that cannot send the Authorization header"}], "responses": {"200": {"description": "Events 'connected' and 'log' (data: id, run_id, source, level, severity, message, timestamp); a comment every 15 s", "content": {"text/event-stream": {"schema": {"type": "string"}}}}, "404": {"description": "No such run", "content": {"application/json": {"schema": {"type": "object", "properties": {"error": {"type": "string"}}}}}}}}},
    "/configs/{id}/archive": {"post": {"summary": "Archive config", "operationId": "archiveConfig", "parameters": [{"name": "id", "in": "path", "required": true, "schema": {"type": "string"}}], "responses": {"200": {"description": "Done", "content": {"application/json": {"schema": {"type": "object", "properties": {"ok": {"type": "boolean"}}}}}}}}},
    "/notifications/count": {"get": {"summary": "Number of unread notifications", "operationId": "unreadNotificationCount", "responses": {"200": {"description": "Count", "content": {"application/json": {"schema": {"type": "object", "properties": {"count": {"type": "integer"}}}}}}}}},
    "/notifications/read-all": {"post": {"summary": "Mark all notifications read", "operationId": "markAllRead", "responses": {"200": {"description": "Done", "content": {"application/json": {"schema": {"type": "object", "properties": {"ok": {"type": "boolean"}}}}}}}}},
    "/settings/retention": {"get": {"summary": "Retention settings", "operationId": "getRetention", "responses": {"200": {"description": "max_run_results 0 means no limit", "content": {"application/json": {"schema": {"type": "object", "properties": {"retention_days": {"type": "integer"}, "max_run_results": {"type": "integer"}}}}}}}}, "put": {"summary": "Change retention settings", "operationId": "putRetention", "requestBody": {"required": true, "content": {"application/json": {"schema": {"type": "object", "properties": {"retention_days": {"type": "integer"}, "max_run_results": {"type": "integer"}}}}}}, "responses": {"200": {"description": "The settings now in force; a negative value is saved as 0", "content": {"application/json": {"schema": {"type": "object", "properties": {"retention_days": {"type": "integer"}, "max_run_results": {"type": "integer"}}}}}}, "400": {"description": "Not JSON", "content": {"application/json": {"schema": {"type": "object", "properties": {"error": {"type": "string"}}}}}}, "422": {"description": "A value is not a whole number", "content": {"application/json": {"schema": {"type": "object", "properties": {"error": {"type": "string"}}}}}}}}},
    "/backup":             { "post": { "summary": "Database backup", "operationId": "backup", "responses": { "200": { "description": "pg_dump stream" } } } }
  }
})openapi";

    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setContentTypeString("application/json");
    // Not a format string: the document is full of braces.
    std::string spec = kSpecTpl;
    const std::string mark = "@VERSION@";
    spec.replace(spec.find(mark), mark.size(), ZION_SERVER_VERSION);
    resp->setBody(std::move(spec));
    cb(resp);
}

}  // namespace zion::rest
