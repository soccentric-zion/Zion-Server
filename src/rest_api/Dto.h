#pragma once
// rest_api/Dto.h — the JSON form of a run and of a result, as the REST API and
// the live stream send them.

#include "repositories/ResultRepository.h"
#include "repositories/RunRepository.h"

#include <json/json.h>

namespace zion::rest {

Json::Value run_to_json(const Run& r);
Json::Value result_to_json(const Result& r);

}  // namespace zion::rest
