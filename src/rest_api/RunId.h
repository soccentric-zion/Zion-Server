#pragma once
// rest_api/RunId.h — every path under /api/v1/runs/{id} needs an existing run.

#include "services/RunService.h"

#include <drogon/drogon.h>

namespace zion::rest {

// The 404 answer if the path names a run that does not exist or an id that is
// not one, else null. Also checks the second run of /runs/{a}/compare/{b}.
drogon::HttpResponsePtr check_run_id(const drogon::HttpRequestPtr& req, RunService& runs);

// Applies check_run_id to every request. Register after require_login.
void require_run(RunService& runs);

}  // namespace zion::rest
