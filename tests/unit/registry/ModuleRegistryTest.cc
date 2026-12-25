// tests/unit/registry/ModuleRegistryTest.cc
#include "config/Settings.h"
#include "registry/ModuleRegistry.h"
#include <gtest/gtest.h>
#include <fstream>
#include <filesystem>
#include <cstdlib>

using zion::ModuleRegistry;

// Write a temp YAML file and verify load().
TEST(ModuleRegistryTest, LoadFromYaml) {
    auto tmp = std::filesystem::temp_directory_path() / "zion_test_registry.yaml";
    {
        std::ofstream f{tmp};
        f << R"(
modules:
  - id: "mod.temp"
    name: "Temperature"
    description: "Reads temperature sensor"
    version: "1.0.0"
    result_type_url: "type.googleapis.com/zion.TempResult"
    config_type_url: "type.googleapis.com/zion.TempConfig"
    modes: ["single_shot", "monitoring"]
)";
    }

    ModuleRegistry reg;
    reg.load(tmp.string());
    EXPECT_EQ(reg.size(), 1u);
    EXPECT_TRUE(reg.has("mod.temp"));

    auto m = reg.find("mod.temp");
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->name, "Temperature");

    std::filesystem::remove(tmp);
}

TEST(ModuleRegistryTest, MissingIdWarnsAndSkips) {
    auto tmp = std::filesystem::temp_directory_path() / "zion_test_registry_bad.yaml";
    {
        std::ofstream f{tmp};
        f << R"(
modules:
  - id: ""
    name: "NoId"
    version: "0.0.1"
    modes: []
)";
    }
    ModuleRegistry reg;
    reg.load(tmp.string());
    EXPECT_EQ(reg.size(), 0u);
    std::filesystem::remove(tmp);
}

// With no ZION_REGISTRY_PATH the server reads the HAL list shipped with it.
TEST(ModuleRegistryTest, DefaultPathHasEveryHalModule) {
    ::setenv("ZION_SESSION_SECRET", "0123456789012345678901234567890123", 1);
    ::unsetenv("ZION_REGISTRY_PATH");
    ModuleRegistry reg;
    reg.load(zion::load_settings().registry_path);
    EXPECT_GE(reg.size(), 53u);
    const auto cpu = reg.find("cpu");
    ASSERT_TRUE(cpu.has_value());
    EXPECT_EQ(cpu->config_type_url, "type.googleapis.com/hal.modules.cpu.Config");
    EXPECT_EQ(cpu->result_type_url, "type.googleapis.com/hal.modules.cpu.Result");
}
