#pragma once
// orchestration/RunSpec.h — what a run executes: a full copy of its test
// config, saved in runs.test_config_snapshot.

#include "registry/ModuleRegistry.h"
#include "repositories/TestConfigRepository.h"

#include <json/json.h>
#include <string>

namespace zion::orchestration {

// {config_id, mode, interval_ms, duration_ms, run_forever, poll_interval_ms,
//  modules: [{module_id, test_names, ...the rest of the config's entry}]}
// An empty test_names means all tests of the module. Entries with
// "enabled": false are left out. Throws ValidationError.
Json::Value build_run_spec(const TestConfig& config, const std::string& mode,
                           const ModuleRegistry& registry);

}  // namespace zion::orchestration
