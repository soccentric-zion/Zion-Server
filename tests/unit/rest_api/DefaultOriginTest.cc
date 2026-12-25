// The Dashboard, served on port 3010, may call the server without any setting.
#include "config/Settings.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>

TEST(DefaultOriginTest, AllowsTheDashboard) {
    ::setenv("ZION_SESSION_SECRET", "0123456789012345678901234567890123", 1);
    ::unsetenv("ZION_CORS_ORIGINS");
    const auto origins = zion::load_settings().cors_origin_list;
    EXPECT_NE(std::find(origins.begin(), origins.end(), "http://localhost:3010"),
              origins.end());
}
