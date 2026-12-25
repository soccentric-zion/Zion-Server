#include "config/Settings.h"

#include <gtest/gtest.h>

#include <cstdlib>

TEST(SettingsStartTest, NeedsNoSessionSecret) {
    ::unsetenv("ZION_SESSION_SECRET");
    EXPECT_NO_THROW(zion::load_settings());
}
