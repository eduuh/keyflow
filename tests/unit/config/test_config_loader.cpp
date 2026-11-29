#include "config/ConfigBuilder.h"
#include "config/ConfigLoader.h"
#include <gtest/gtest.h>

using namespace keyflow;

namespace {

constexpr const char *kSimpleConfig = R"({
  "version": "2.0",
  "name": "Simple",
  "remapping": { "CapsLock": "Escape" }
})";

constexpr const char *kComplexConfig = R"({
  "version": "2.0",
  "remapping": { "CapsLock": "Escape", "A": "B" },
  "layers": [{
    "name": "nav",
    "triggers": ["RightAlt"],
    "mappings": { "H": "Left", "J": "Down" }
  }],
  "noModCombos": [{ "key": "1", "output": "Exclaim", "shift": true }]
})";

constexpr const char *kInvalidKeyConfig = R"({
  "version": "2.0",
  "remapping": { "INVALID_KEY_NAME_123": "A" }
})";

class ShippedConfigTest : public testing::TestWithParam<const char *> {};

} // namespace

TEST(ConfigLoaderTest, LoadsSimpleConfigFromString) {
  JsonConfig config = ConfigLoader::loadFromString(kSimpleConfig);
  EXPECT_EQ(config.name, "Simple");
  EXPECT_EQ(config.remapping["CapsLock"], "Escape");
}

TEST(ConfigLoaderTest, LoadsComplexConfigFromString) {
  JsonConfig config = ConfigLoader::loadFromString(kComplexConfig);
  EXPECT_EQ(config.remapping.size(), 2u);
  EXPECT_EQ(config.layers.size(), 1u);
  EXPECT_EQ(config.noModCombos.size(), 1u);
}

constexpr const char *kOverrideConfig = R"({
  "version": "1.0",
  "remapping": { "A": "B", "C": "D" },
  "disableCapsLock": false,
  "platformOverrides": {
    "linux": {
      "remapping": { "A": "F", "PrintScreen": "LeftWin" },
      "disableCapsLock": true,
      "layers": [{
        "name": "linux-nav",
        "trigger": "RALT",
        "mappings": { "H": "Left" }
      }]
    },
    "windows": {
      "remapping": { "A": "G" }
    }
  }
})";

TEST(ConfigLoaderTest, AppliesRequestedPlatformOverrideLast) {
  const auto linuxConfig = ConfigLoader::loadFromString(kOverrideConfig, ConfigPlatform::Linux);
  EXPECT_EQ(linuxConfig.remapping.at("A"), "F");
  EXPECT_EQ(linuxConfig.remapping.at("C"), "D");
  EXPECT_EQ(linuxConfig.remapping.at("PrintScreen"), "LeftWin");
  EXPECT_TRUE(linuxConfig.disableCapsLock);
  ASSERT_EQ(linuxConfig.layers.size(), 1u);
  EXPECT_EQ(linuxConfig.layers.front().name, "linux-nav");

  const auto windows = ConfigLoader::loadFromString(kOverrideConfig, ConfigPlatform::Windows);
  EXPECT_EQ(windows.remapping.at("A"), "G");
  EXPECT_EQ(windows.remapping.count("PrintScreen"), 0u);
  EXPECT_FALSE(windows.disableCapsLock);
  EXPECT_TRUE(windows.layers.empty());

  // No entry for mac, and None applies nothing: both see the base config.
  for (auto platform : {ConfigPlatform::Mac, ConfigPlatform::None}) {
    const auto base = ConfigLoader::loadFromString(kOverrideConfig, platform);
    EXPECT_EQ(base.remapping.at("A"), "B");
    EXPECT_EQ(base.remapping.size(), 2u);
    EXPECT_FALSE(base.disableCapsLock);
  }
}

TEST(ConfigLoaderTest, DefaultPlatformIsTheBuildPlatform) {
  const auto byDefault = ConfigLoader::loadFromString(kOverrideConfig);
  const auto explicitly =
      ConfigLoader::loadFromString(kOverrideConfig, currentConfigPlatform());
  EXPECT_EQ(byDefault.remapping, explicitly.remapping);
  EXPECT_EQ(byDefault.disableCapsLock, explicitly.disableCapsLock);
  EXPECT_EQ(byDefault.layers.size(), explicitly.layers.size());
}

// A malformed override only matters to the platform that would apply it.
TEST(ConfigLoaderTest, MalformedOverrideOnlyFailsItsOwnPlatform) {
  const char *json = R"({"version":"1.0","platformOverrides":{"mac":5}})";
  EXPECT_THROW((void)ConfigLoader::loadFromString(json, ConfigPlatform::Mac),
               std::runtime_error);
  EXPECT_NO_THROW((void)ConfigLoader::loadFromString(json, ConfigPlatform::Linux));
  EXPECT_NO_THROW((void)ConfigLoader::loadFromString(json, ConfigPlatform::Windows));
}

// The shipped config's Linux override remaps LeftCtrl/PrintScreen and makes
// WIN_MOD pass through; every other platform keeps the base layout.
TEST(ConfigLoaderTest, ShippedConfigPerPlatform) {
  const auto linuxConfig = ConfigLoader::loadFromFile(KEYFLOW_CONFIG_PATH, ConfigPlatform::Linux);
  EXPECT_EQ(linuxConfig.remapping.at("LeftCtrl"), "LeftAlt");
  EXPECT_EQ(linuxConfig.remapping.at("PrintScreen"), "LeftWin");
  ASSERT_EQ(linuxConfig.customModifiers.size(), 1u);
  EXPECT_FALSE(linuxConfig.customModifiers.front().blockOutput);

  for (auto platform : {ConfigPlatform::Windows, ConfigPlatform::Mac, ConfigPlatform::None}) {
    const auto config = ConfigLoader::loadFromFile(KEYFLOW_CONFIG_PATH, platform);
    EXPECT_EQ(config.remapping.at("LeftCtrl"), "LeftCtrl");
    EXPECT_EQ(config.remapping.count("PrintScreen"), 0u);
    ASSERT_EQ(config.customModifiers.size(), 1u);
    EXPECT_TRUE(config.customModifiers.front().blockOutput);
    EXPECT_TRUE(ConfigLoader::validate(config).valid);
  }
  EXPECT_TRUE(ConfigLoader::validate(linuxConfig).valid);
}

TEST(ConfigLoaderTest, NonExistentFileThrows) {
  EXPECT_THROW(
      {
        [[maybe_unused]] auto c =
            ConfigLoader::loadFromFile("nonexistent.json");
      },
      std::runtime_error);
}

TEST(ConfigLoaderTest, MalformedJSONThrows) {
  EXPECT_THROW(
      {
        [[maybe_unused]] auto c =
            ConfigLoader::loadFromString("{ invalid json }");
      },
      std::runtime_error);
}

TEST(ConfigLoaderTest, EmptyStringThrows) {
  EXPECT_THROW(
      { [[maybe_unused]] auto c = ConfigLoader::loadFromString(""); },
      std::runtime_error);
}

TEST(ConfigLoaderValidationTest, ValidationCatchesUnknownKey) {
  JsonConfig config = ConfigLoader::loadFromString(kInvalidKeyConfig);
  ValidationResult result = ConfigLoader::validate(config);
  EXPECT_FALSE(result.valid);
  EXPECT_FALSE(result.errors.empty());
}

TEST(ConfigLoaderValidationTest, ValidConfigPasses) {
  JsonConfig config;
  config.remapping["A"] = "B";
  EXPECT_TRUE(ConfigLoader::validate(config).valid);
}

TEST(ConfigLoaderTest, LayerMetadataIsNotAKeyMapping) {
  const auto config = ConfigLoader::loadFromString(R"({
    "version": "1.0",
    "layers": [{
      "name": "nav",
      "trigger": "RALT",
      "mappings": {
        "_comment": "Navigation keys",
        "_note": "Ignored metadata",
        "H": "Left"
      }
    }]
  })");

  ASSERT_EQ(config.layers.size(), 1u);
  EXPECT_EQ(config.layers.front().mappings.size(), 1u);
  EXPECT_EQ(config.layers.front().mappings.at("H"), "Left");
  EXPECT_TRUE(ConfigLoader::validate(config).valid);
  Pipeline pipeline;
  EXPECT_TRUE(ConfigBuilder::buildPipeline(config, pipeline));
}

TEST(ConfigLoaderValidationTest, DeclaredCustomLayerTriggerPasses) {
  const auto config = ConfigLoader::loadFromString(R"({
    "version": "1.0",
    "customModifiers": [{
      "key": "LeftWin",
      "modifierName": "WIN_MOD"
    }],
    "layers": [{
      "name": "Win",
      "trigger": "WIN_MOD",
      "mappings": { "J": "KP_7" }
    }]
  })");

  const auto result = ConfigLoader::validate(config);
  EXPECT_TRUE(result.valid) << testing::PrintToString(result.errors);
  Pipeline pipeline;
  EXPECT_TRUE(ConfigBuilder::buildPipeline(config, pipeline));
}

TEST(ConfigLoaderValidationTest, StandardModifierAliasesMatchBuilder) {
  const auto config = ConfigLoader::loadFromString(R"({
    "version": "1.0",
    "layers": [{
      "name": "nav",
      "triggers": ["RALT", "MOD11", "LALT", "MOD12", "MOD13", "PRINT"],
      "mappings": { "H": "Left" }
    }]
  })");

  const auto result = ConfigLoader::validate(config);
  EXPECT_TRUE(result.valid) << testing::PrintToString(result.errors);
  Pipeline pipeline;
  EXPECT_TRUE(ConfigBuilder::buildPipeline(config, pipeline));
}

TEST(ConfigLoaderValidationTest, UndeclaredLayerTriggerFails) {
  const auto config = ConfigLoader::loadFromString(R"({
    "version": "1.0",
    "layers": [{
      "name": "nav",
      "trigger": "UNKNOWN_MOD",
      "mappings": { "H": "Left" }
    }]
  })");

  const auto result = ConfigLoader::validate(config);
  EXPECT_FALSE(result.valid);
  ASSERT_EQ(result.errors.size(), 1u);
  EXPECT_EQ(result.errors.front().first, "layers[0].trigger");
}

TEST(ConfigLoaderValidationTest, NonModifierKeyCannotTriggerLayer) {
  const auto config = ConfigLoader::loadFromString(R"({
    "version": "1.0",
    "layers": [{
      "name": "nav",
      "trigger": "A",
      "mappings": { "H": "Left" }
    }]
  })");

  const auto result = ConfigLoader::validate(config);
  EXPECT_FALSE(result.valid);
  ASSERT_EQ(result.errors.size(), 1u);
  EXPECT_EQ(result.errors.front().first, "layers[0].trigger");
}

// The builder only builds validated configs; production validates first.
TEST(ConfigBuilderTest, RejectsConfigThatFailsValidation) {
  const auto config = ConfigLoader::loadFromString(R"({
    "version": "1.0",
    "layers": [{ "name": "", "trigger": "LALT", "mappings": { "H": "Left" } }]
  })");
  Pipeline pipeline;
  EXPECT_FALSE(ConfigBuilder::buildPipeline(config, pipeline));
  EXPECT_EQ(pipeline.processorCount(), 0u);
}

// A custom modifier may reuse a standard name; the standard meaning wins for
// layer triggers, everywhere the trigger is resolved.
TEST(ResolveConfigTest, StandardTriggerNameWinsOverCustomModifier) {
  const auto config = ConfigLoader::loadFromString(R"({
    "version": "1.0",
    "customModifiers": [{ "key": "Space", "modifierName": "LALT" }],
    "layers": [{ "name": "nav", "trigger": "LALT", "mappings": { "H": "Left" } }]
  })");
  const auto resolved = resolveConfig(config);
  ASSERT_TRUE(resolved.validation.valid);
  ASSERT_EQ(resolved.config.layers.size(), 1u);
  ASSERT_EQ(resolved.config.layers[0].triggers.size(), 1u);
  EXPECT_EQ(resolved.config.layers[0].triggers[0].bit,
            static_cast<uint32_t>(ModifierBit::LeftAlt));
  EXPECT_EQ(resolved.config.customModifiers[0].bit, ModifierBit::Custom1);
}

TEST_P(ShippedConfigTest, ValidatesAndBuildsUnchanged) {
  const auto config = ConfigLoader::loadFromFile(GetParam());

  const auto result = ConfigLoader::validate(config);
  EXPECT_TRUE(result.valid) << testing::PrintToString(result.errors);
  Pipeline pipeline;
  EXPECT_TRUE(ConfigBuilder::buildPipeline(config, pipeline));
}

INSTANTIATE_TEST_SUITE_P(WindowsConfigurations, ShippedConfigTest,
                         testing::Values(KEYFLOW_CONFIG_PATH,
                                         KEYFLOW_DESIGNER_CONFIG_PATH));
