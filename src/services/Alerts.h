#pragma once
// services/Alerts.h — checks results against the alert rules.

#include "repositories/AlertRepository.h"
#include "repositories/NotificationRepository.h"
#include "repositories/ResultRepository.h"

namespace zion {

class Alerts {
public:
    // Raises an "alert.raised" notification for every enabled rule of the
    // result's module that its value meets; once per rule and run.
    void check(const Result& result);

private:
    AlertRepository        rules_;
    NotificationRepository notifications_;
};

}  // namespace zion
