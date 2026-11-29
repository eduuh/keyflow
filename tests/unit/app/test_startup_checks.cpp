#include "app/StartupChecks.h"
#include "config/ConfigLoader.h"

#include <gtest/gtest.h>

#include <set>

using namespace keyflow;

namespace {

class LimitedHardware : public IHardwareIO {
  public:
    explicit LimitedHardware(std::set<uint16_t> unsupported) : unsupported_(std::move(unsupported)) {}
    bool initialize() noexcept override { return true; }
    void shutdown() noexcept override {}
    std::optional<KeyEvent> waitForKey(int) noexcept override { return std::nullopt; }
    void sendKey(uint16_t, bool) noexcept override {}
    bool isInitialized() const noexcept override { return true; }
    bool supportsKey(uint16_t key) const noexcept override { return unsupported_.count(key) == 0; }

  private:
    std::set<uint16_t> unsupported_;
};

ResolvedConfig resolve(const char* json) {
    auto resolved = resolveConfig(ConfigLoader::loadFromString(json));
    EXPECT_TRUE(resolved.validation.valid);
    return resolved.config;
}

} // namespace

TEST(StartupChecksTest, ShippedConfigRunsOnFullBackend) {
    for (auto platform : {ConfigPlatform::Windows, ConfigPlatform::Linux}) {
        auto resolved = resolveConfig(ConfigLoader::loadFromFile(KEYFLOW_CONFIG_PATH, platform));
        ASSERT_TRUE(resolved.validation.valid);
        EXPECT_EQ(checkBackendSupport(resolved.config, LimitedHardware({})), std::nullopt);
        EXPECT_EQ(checkLinuxShiftMappings(resolved.config), std::nullopt);
    }
}

TEST(StartupChecksTest, ReportsUnsupportedLayerOutputByName) {
    const auto config = resolve(R"({"version":"1.0",
        "layers":[{"name":"nav","trigger":"RALT","mappings":{"H":"Left"}}]})");
    EXPECT_EQ(checkBackendSupport(config, LimitedHardware({SC_LEFT})),
              std::optional<std::string>("[Config] Unsupported output: Left"));
}

TEST(StartupChecksTest, ReportsMissingShiftForShiftedCombo) {
    const auto config = resolve(R"({"version":"1.0",
        "noModCombos":[{"key":"1","output":"1","shift":true}]})");
    EXPECT_EQ(checkBackendSupport(config, LimitedHardware({SC_LSHIFT})),
              std::optional<std::string>("[Config] Backend cannot inject Shift"));
}

// Remaps are checked before combos, matching the order main() always used.
TEST(StartupChecksTest, ReportsFirstProblemInBehaviorOrder) {
    const auto config = resolve(R"({"version":"1.0",
        "remapping":{"A":"B"},
        "noModCombos":[{"key":"1","output":"1","shift":true}]})");
    EXPECT_EQ(checkBackendSupport(config, LimitedHardware({SC_B, SC_LSHIFT})),
              std::optional<std::string>("[Config] Unsupported output: B"));
}

// Custom modifiers have no output key and NOP outputs send nothing.
TEST(StartupChecksTest, IgnoresCustomModifierKeysAndNopOutputs) {
    const auto config = resolve(R"({"version":"1.0",
        "remapping":{"CapsLock":"NOP"},
        "customModifiers":[{"key":"Space","modifierName":"SP"}]})");
    EXPECT_EQ(checkBackendSupport(config, LimitedHardware({SC_SPACE, SC_NOP, SC_CAPSLOCK})),
              std::nullopt);
}

TEST(StartupChecksTest, LinuxRejectsUnshiftedShiftMapping) {
    const auto unshifted = resolve(R"({"version":"1.0",
        "layers":[{"name":"sym","trigger":"RALT","mappings":{},
                   "shiftMappings":[{"key":"T","output":"6","shift":false}]}]})");
    EXPECT_EQ(checkLinuxShiftMappings(unshifted),
              std::optional<std::string>(
                  "[Config] Linux cannot activate shiftMappings with shift=false"));

    const auto shifted = resolve(R"({"version":"1.0",
        "layers":[{"name":"sym","trigger":"RALT","mappings":{},
                   "shiftMappings":[{"key":"T","output":"6"}]}]})");
    EXPECT_EQ(checkLinuxShiftMappings(shifted), std::nullopt);
}
