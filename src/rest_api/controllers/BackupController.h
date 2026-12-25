#pragma once
// rest_api/controllers/BackupController.h — database backup (admin only)
#include "config/Settings.h"

#include <drogon/HttpController.h>

namespace zion::rest {

class BackupController : public drogon::HttpController<BackupController, false> {
public:
    explicit BackupController(DbSettings db) : db_(std::move(db)) {}

    METHOD_LIST_BEGIN
    ADD_METHOD_TO(BackupController::backup, "/api/v1/backup", drogon::Post);
    METHOD_LIST_END

    // POST /api/v1/backup — the database as a plain SQL dump (pg_dump)
    void backup(const drogon::HttpRequestPtr&,
                std::function<void(const drogon::HttpResponsePtr&)>&&);

private:
    DbSettings db_;
};

}  // namespace zion::rest
