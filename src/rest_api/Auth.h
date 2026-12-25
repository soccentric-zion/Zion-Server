#pragma once
// rest_api/Auth.h — every request needs a token, except the few public ones.
// See docs/api-contract.md.

#include "services/AuthService.h"

#include <drogon/drogon.h>

#include <string>

namespace zion::rest {

// The token of a request: "Authorization: Bearer <token>", or ?access_token=
// on the GET paths a browser opens without headers. Empty if there is none.
std::string request_token(const drogon::HttpRequestPtr& req);

// Null if the request may go on (its "user_id" attribute is then set unless the
// path is public), else the 401 answer.
drogon::HttpResponsePtr check_login(const drogon::HttpRequestPtr& req, AuthService& auth);

// Applies check_login to every request.
void require_login(AuthService& auth);

}  // namespace zion::rest
