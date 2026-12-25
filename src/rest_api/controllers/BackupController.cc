#include "rest_api/controllers/BackupController.h"

#include <drogon/HttpResponse.h>
#include <json/json.h>
#include <spdlog/spdlog.h>

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <ctime>
#include <fcntl.h>
#include <optional>
#include <string>
#include <vector>

namespace zion::rest {

namespace {

// Runs pg_dump without a shell; the password goes in its environment only.
std::optional<std::string> dump(const DbSettings& db) {
    std::vector<std::string> args{"pg_dump",
                                  "--format=plain",
                                  "--no-password",
                                  "--host=" + db.host,
                                  "--port=" + std::to_string(db.port),
                                  "--username=" + db.user,
                                  "--dbname=" + db.name};
    std::vector<std::string> env;
    for (char** e = environ; *e != nullptr; ++e) {
        if (std::string{*e}.rfind("PGPASSWORD=", 0) != 0) env.emplace_back(*e);
    }
    env.push_back("PGPASSWORD=" + db.password);
    std::vector<char*> argv, envp;
    for (auto& a : args) argv.push_back(a.data());
    for (auto& e : env) envp.push_back(e.data());
    argv.push_back(nullptr);
    envp.push_back(nullptr);

    int out[2];
    if (::pipe2(out, O_CLOEXEC) != 0) return std::nullopt;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, out[1], STDOUT_FILENO);
    pid_t child = -1;
    const int started =
        ::posix_spawnp(&child, "pg_dump", &actions, nullptr, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&actions);
    ::close(out[1]);
    if (started != 0) {
        ::close(out[0]);
        spdlog::error("backup: pg_dump could not be started");
        return std::nullopt;
    }

    std::string text;
    char buf[65536];
    ssize_t n = 0;
    while ((n = ::read(out[0], buf, sizeof(buf))) > 0 || (n < 0 && errno == EINTR)) {
        if (n > 0) text.append(buf, static_cast<std::size_t>(n));
    }
    ::close(out[0]);
    int status = 0;
    if (::waitpid(child, &status, 0) != child || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0) {
        return std::nullopt;  // pg_dump has said why on stderr
    }
    return text;
}

}  // namespace

void BackupController::backup(const drogon::HttpRequestPtr& /*req*/,
                              std::function<void(const drogon::HttpResponsePtr&)>&& cb) {
    auto text = dump(db_);
    if (!text) {
        Json::Value err;
        err["error"] = "pg_dump failed, see the server log";
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(drogon::k500InternalServerError);
        cb(resp);
        return;
    }

    const std::time_t now = std::time(nullptr);
    std::tm utc{};
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y%m%dT%H%M%SZ", gmtime_r(&now, &utc));

    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setContentTypeString("application/sql");
    resp->addHeader("Content-Disposition",
                    std::string{"attachment; filename=\"zion-backup-"} + stamp + ".sql\"");
    resp->setBody(std::move(*text));
    cb(resp);
}

}  // namespace zion::rest
