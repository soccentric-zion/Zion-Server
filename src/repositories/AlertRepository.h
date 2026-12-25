#pragma once
// repositories/AlertRepository.h — threshold alert rules.

#include <optional>
#include <string>
#include <vector>

namespace zion {

struct AlertRule {
    std::string id;
    std::string module_id;
    std::string field_path;  // a metric or monitoring value, e.g. "metrics.temp_c"
    std::string op;          // > < >= <= ==
    double      threshold = 0;
    std::string severity = "warning";  // info, warning, critical
    bool        enabled = true;
    std::string created_at;
    std::string created_by;
};

class AlertRepository {
public:
    AlertRule                create(const AlertRule& rule);
    std::optional<AlertRule> find_by_id(const std::string& id);
    std::vector<AlertRule>   list();
    std::vector<AlertRule>   enabled_for(const std::string& module_id);
    void                     update(const AlertRule& rule);
    bool                     remove(const std::string& id);
};

}  // namespace zion
