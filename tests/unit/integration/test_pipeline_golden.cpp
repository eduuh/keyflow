// Golden characterization tests. They record what the current config loader,
// pipeline and OutputDispatcher actually do and fail on any difference, so
// refactors can prove they did not change behaviour.
//
// Regenerate the fixtures only when a behaviour change is intended:
//   KEYFLOW_UPDATE_GOLDEN=1 ctest --test-dir <build> -R Golden

#include "app/OutputDispatcher.h"
#include "config/BehaviorEnumerator.h"
#include "config/ConfigLoader.h"
#include "fixtures/PipelineHarness.h"
#include "hardware/Scancodes.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace keyflow;
using namespace keyflow::testing;

namespace {

// ---------------------------------------------------------------- fixtures

std::string goldenPath(const std::string& name) {
    return std::string(KEYFLOW_GOLDEN_DIR) + "/" + name;
}

std::vector<std::string> readLines(const std::string& path) {
    std::vector<std::string> lines;
    std::ifstream in(path, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back(); // tolerate CRLF checkouts
        }
        lines.push_back(line);
    }
    return lines;
}

bool updatingGolden() {
#ifdef _MSC_VER
#    pragma warning(push)
#    pragma warning(disable : 4996) // getenv: read-only use in a test
#endif
    const char* update = std::getenv("KEYFLOW_UPDATE_GOLDEN");
#ifdef _MSC_VER
#    pragma warning(pop)
#endif
    return update != nullptr && std::string(update) == "1";
}

void expectGolden(const std::string& name, const std::vector<std::string>& actual) {
    const std::string path = goldenPath(name);
    if (updatingGolden()) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(out.good()) << "cannot write " << path;
        for (const auto& line : actual) {
            out << line << '\n';
        }
        return;
    }

    const auto expected = readLines(path);
    ASSERT_FALSE(expected.empty()) << "missing golden fixture " << path
                                   << " (run with KEYFLOW_UPDATE_GOLDEN=1)";
    if (expected == actual) {
        return;
    }
    std::ostringstream diff;
    int shown = 0;
    const size_t n = std::max(expected.size(), actual.size());
    for (size_t i = 0; i < n && shown < 20; ++i) {
        const std::string e = i < expected.size() ? expected[i] : "<none>";
        const std::string a = i < actual.size() ? actual[i] : "<none>";
        if (e != a) {
            diff << "  line " << i + 1 << "\n    expected: " << e << "\n    actual:   " << a
                 << "\n";
            ++shown;
        }
    }
    ADD_FAILURE() << name << " differs from golden (" << expected.size() << " expected lines, "
                  << actual.size() << " actual):\n"
                  << diff.str();
}

std::string hex(unsigned value, int width = 4) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%0*X", width, value);
    return buf;
}

// ------------------------------------------------------- platform variants

const char* currentPlatformKey() {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "mac";
#elif defined(__linux__)
    return "linux";
#else
    return nullptr;
#endif
}

// The loader only applies the override for the platform it was compiled on.
// Re-keying the wanted override under the current platform's name lets every
// platform's view of the config go through the real loader on any host.
std::string configVariant(const nlohmann::json& raw, const std::string& variant) {
    nlohmann::json copy = raw;
    copy.erase("platformOverrides");
    if (variant != "base") {
        const char* here = currentPlatformKey();
        if (here != nullptr) {
            copy["platformOverrides"] = {{here, raw.at("platformOverrides").at(variant)}};
        }
    }
    return copy.dump();
}

std::vector<std::string> variants(const nlohmann::json& raw) {
    std::vector<std::string> out{"base"};
    if (raw.contains("platformOverrides")) {
        for (const auto& [key, value] : raw["platformOverrides"].items()) {
            (void)value;
            out.push_back(key);
        }
    }
    std::sort(out.begin() + 1, out.end());
    return out;
}

nlohmann::json loadRawConfig() {
    std::ifstream in(KEYFLOW_CONFIG_PATH);
    return nlohmann::json::parse(in);
}

// ------------------------------------------------------ dispatcher driving

class RecordingHardware : public IHardwareIO {
  public:
    bool initialize() noexcept override { return true; }
    void shutdown() noexcept override {}
    std::optional<KeyEvent> waitForKey(int) noexcept override { return std::nullopt; }
    void sendKey(uint16_t key, bool down) noexcept override { events.emplace_back(key, down); }
    bool sendEvent(const KeyEvent& event) noexcept override {
        events.push_back(event);
        return true;
    }
    bool isInitialized() const noexcept override { return true; }
    std::vector<KeyEvent> events;
};

char actionLetter(KeyAction action) {
    switch (action) {
        case KeyAction::Press:
            return 'P';
        case KeyAction::Release:
            return 'R';
        case KeyAction::Repeat:
            return 'T';
    }
    return '?';
}

std::string formatEvent(const KeyEvent& e) {
    std::string out(1, actionLetter(e.action));
    out += hex(e.scancode);
    if (e.source != 0) {
        out += "@" + std::to_string(e.source);
    }
    if (e.native) {
        out += "n";
    }
    return out;
}

std::string formatEvents(const std::vector<KeyEvent>& events) {
    std::string out;
    for (const auto& e : events) {
        if (!out.empty()) {
            out += ' ';
        }
        out += formatEvent(e);
    }
    return out.empty() ? "-" : out;
}

// Every Set-1 scancode the canonical namespace can express.
std::vector<uint16_t> keyUniverse() {
    std::vector<uint16_t> keys;
    for (uint16_t sc = 0x01; sc <= 0x7F; ++sc) {
        keys.push_back(sc);
    }
    for (uint16_t sc = 0xE001; sc <= 0xE07F; ++sc) {
        keys.push_back(sc);
    }
    keys.push_back(SC_PAUSE);
    return keys;
}

std::vector<std::vector<uint16_t>> holdContexts(const JsonConfig& config) {
    std::vector<uint16_t> singles{SC_LSHIFT, SC_RSHIFT, SC_LCTRL, SC_RCTRL,      SC_LALT,
                                  SC_RALT,   SC_LWIN,   SC_RWIN,  SC_PRINTSCREEN};
    for (const auto& cm : config.customModifiers) {
        if (auto sc = KeyNameMapper::nameToScancode(cm.key)) {
            if (std::find(singles.begin(), singles.end(), *sc) == singles.end()) {
                singles.push_back(*sc);
            }
        }
    }
    std::vector<std::vector<uint16_t>> contexts{{}};
    for (auto sc : singles) {
        contexts.push_back({sc});
    }
    // Shift held together with each other context: covers shifted layers and
    // Shift-injected combos while physical Shift is down.
    for (auto shift : {SC_LSHIFT, SC_RSHIFT}) {
        for (auto sc : singles) {
            if (sc != SC_LSHIFT && sc != SC_RSHIFT) {
                contexts.push_back({shift, sc});
            }
        }
    }
    return contexts;
}

std::string formatContext(const std::vector<uint16_t>& held) {
    if (held.empty()) {
        return "none";
    }
    std::string out;
    for (auto sc : held) {
        out += (out.empty() ? "" : "+") + hex(sc);
    }
    return out;
}

// Like formatEvents, but the tapped key's own code is written as "K" so keys
// that behave the same way under a context share one pattern.
std::string formatPattern(const std::vector<KeyEvent>& events, uint16_t key) {
    std::string out;
    for (const auto& e : events) {
        std::string one = formatEvent(e);
        if (e.scancode == key && !e.native) {
            one = std::string(1, one[0]) + "K" + one.substr(5);
        }
        out += (out.empty() ? "" : " ") + one;
    }
    return out.empty() ? "-" : out;
}

// Hold the context keys, tap the key (press, repeat, release), then release
// the context in reverse order, all through one long-lived dispatcher. Keys
// whose output follows the same pattern are grouped on one line.
std::vector<std::string> driveMatrix(PipelineHarness& harness) {
    RecordingHardware hardware;
    OutputDispatcher dispatcher(harness.pipeline(), hardware);
    std::vector<std::string> lines;

    for (const auto& held : holdContexts(harness.config())) {
        std::vector<std::pair<std::string, std::string>> groups; // pattern -> keys, in first-seen order
        for (auto key : keyUniverse()) {
            if (std::find(held.begin(), held.end(), key) != held.end()) {
                continue;
            }
            std::vector<KeyEvent> input;
            for (auto sc : held) {
                input.emplace_back(sc, KeyAction::Press);
            }
            input.emplace_back(key, KeyAction::Press);
            input.emplace_back(key, KeyAction::Repeat);
            input.emplace_back(key, KeyAction::Release);
            for (auto it = held.rbegin(); it != held.rend(); ++it) {
                input.emplace_back(*it, KeyAction::Release);
            }

            hardware.events.clear();
            bool ok = true;
            for (const auto& e : input) {
                ok = dispatcher.process(e) && ok;
            }
            const uint32_t mods = harness.currentModifiers();

            std::string pattern = formatPattern(hardware.events, key);
            if (!ok) {
                pattern += " !fail";
            }
            if (mods != 0) {
                pattern += " mods=" + hex(mods, 8);
            }
            auto group = std::find_if(groups.begin(), groups.end(),
                                      [&](const auto& g) { return g.first == pattern; });
            if (group == groups.end()) {
                groups.emplace_back(pattern, hex(key));
            } else {
                group->second += " " + hex(key);
            }
        }
        for (const auto& [pattern, keys] : groups) {
            lines.push_back(formatContext(held) + " | " + pattern + " | " + keys);
        }
    }
    return lines;
}

struct Script {
    Script(const char* n, std::vector<KeyEvent> e, bool shutdown = false)
        : name(n), events(std::move(e)), shutdownAfter(shutdown) {}
    const char* name;
    std::vector<KeyEvent> events;
    bool shutdownAfter;
};

// Hand-written sequences for interactions the matrix does not reach.
std::vector<Script> chordScripts() {
    using A = KeyAction;
    return {
        {"layer-trigger-released-first",
         {{SC_RALT, A::Press}, {SC_K, A::Press}, {SC_RALT, A::Release}, {SC_K, A::Repeat},
          {SC_K, A::Release}}},
        {"layer-switch-while-key-held",
         {{SC_LALT, A::Press}, {SC_J, A::Press}, {SC_RALT, A::Press}, {SC_J, A::Release},
          {SC_J, A::Press}, {SC_J, A::Release}, {SC_RALT, A::Release}, {SC_LALT, A::Release}}},
        {"custom-mod-then-key",
         {{SC_LWIN, A::Press}, {SC_H, A::Press}, {SC_H, A::Release}, {SC_LWIN, A::Release}}},
        {"shift-held-then-shift-combo",
         {{SC_LSHIFT, A::Press}, {SC_1, A::Press}, {SC_1, A::Release}, {SC_LSHIFT, A::Release}}},
        {"two-shift-combos-overlap",
         {{SC_1, A::Press}, {SC_GRAVE, A::Press}, {SC_1, A::Release}, {SC_GRAVE, A::Release}}},
        {"same-key-two-sources",
         {{SC_A, A::Press, 1}, {SC_A, A::Press, 2}, {SC_A, A::Repeat, 2}, {SC_A, A::Repeat, 1},
          {SC_A, A::Release, 1}, {SC_A, A::Release, 2}}},
        {"same-output-two-inputs",
         {{SC_RALT, A::Press}, {SC_K, A::Press}, {SC_RALT, A::Release}, {SC_LEFT, A::Press},
          {SC_K, A::Release}, {SC_LEFT, A::Release}}},
        {"repeat-without-press", {{SC_A, A::Repeat}, {SC_A, A::Release}}},
        {"native-passthrough",
         {{0x0123, A::Press, 0, true}, {0x0123, A::Repeat, 0, true},
          {0x0123, A::Release, 0, true}}},
        {"shutdown-with-keys-held",
         {{SC_LSHIFT, A::Press}, {SC_RALT, A::Press}, {SC_K, A::Press}, {SC_1, A::Press}},
         true},
        {"capslock-tap", {{SC_CAPSLOCK, A::Press}, {SC_CAPSLOCK, A::Release}}},
    };
}

// OutputDispatcher::shutdown() guarantees ordinary keys are released before
// modifiers. Within each group the order follows unordered_map iteration,
// which differs between standard libraries, so each group is sorted. A
// modifier released before an ordinary key is flagged.
std::string formatShutdown(const std::vector<KeyEvent>& events) {
    std::vector<std::string> ordinary;
    std::vector<std::string> modifiers;
    bool orderBroken = false;
    for (const auto& e : events) {
        const bool modifier = !e.native && isModifierKey(e.scancode);
        orderBroken = orderBroken || (!modifier && !modifiers.empty());
        (modifier ? modifiers : ordinary).push_back(formatEvent(e));
    }
    std::sort(ordinary.begin(), ordinary.end());
    std::sort(modifiers.begin(), modifiers.end());
    std::string out;
    for (const auto* group : {&ordinary, &modifiers}) {
        for (const auto& e : *group) {
            out += (out.empty() ? "" : " ") + e;
        }
    }
    if (orderBroken) {
        out += " !modifier-before-key";
    }
    return out.empty() ? "-" : out;
}

std::vector<std::string> driveScripts(const std::string& config) {
    std::vector<std::string> lines;
    for (const auto& script : chordScripts()) {
        auto harness = PipelineHarness::fromConfigString(config);
        RecordingHardware hardware;
        OutputDispatcher dispatcher(harness.pipeline(), hardware);
        std::string line = std::string(script.name) + ":";
        for (const auto& e : script.events) {
            hardware.events.clear();
            const bool ok = dispatcher.process(e);
            line += " [" + formatEvent(e) + " -> " + formatEvents(hardware.events) +
                    (ok ? "" : " !fail") + "]";
        }
        if (script.shutdownAfter) {
            hardware.events.clear();
            dispatcher.shutdown();
            line += " [shutdown -> " + formatShutdown(hardware.events) + "]";
        }
        line += " mods=" + hex(harness.currentModifiers(), 8);
        lines.push_back(line);
    }
    return lines;
}

// ---------------------------------------------------------------- behaviors

std::vector<std::string> behaviorLines(const JsonConfig& config) {
    std::vector<std::string> lines;
    for (const auto& b : enumerateBehaviors(config, "config.json")) {
        lines.push_back(b.id + " kind=" + behaviorKindName(b.kind) + " in=" +
                        hex(b.physicalScancode) + " out=" + hex(b.expectedOutputScancode) +
                        " shift=" + (b.expectedInjectShift ? "1" : "0") +
                        " bit=" + hex(b.triggerModifierBit, 8) +
                        " block=" + (b.blockOutput ? "1" : "0") + " layer=" + b.layerName);
    }
    std::sort(lines.begin(), lines.end());
    return lines;
}

// --------------------------------------------------------------- validation

struct ConfigCase {
    const char* name;
    const char* json;
};

// One case per load/validate failure path, plus valid edge cases.
std::vector<ConfigCase> validationCases() {
    return {
        {"valid-minimal", R"({"version":"1.0"})"},
        {"valid-comment-keys", R"({"version":"1.0","remapping":{"_comment":"x","A":"B"}})"},
        {"missing-version", R"({"remapping":{"A":"B"}})"},
        {"remap-non-string-ignored", R"({"version":"1.0","remapping":{"A":5}})"},
        {"remap-unknown-key", R"({"version":"1.0","remapping":{"Nope":"B"}})"},
        {"remap-unknown-target", R"({"version":"1.0","remapping":{"A":"Nope"}})"},
        {"nomod-not-array", R"({"version":"1.0","noModCombos":{}})"},
        {"nomod-missing-output", R"({"version":"1.0","noModCombos":[{"key":"A"}]})"},
        {"nomod-unknown-names",
         R"({"version":"1.0","noModCombos":[{"key":"Nope","output":"Nada"}]})"},
        {"custom-not-array", R"({"version":"1.0","customModifiers":{}})"},
        {"custom-missing-name", R"({"version":"1.0","customModifiers":[{"key":"A"}]})"},
        {"custom-bad-values",
         R"({"version":"1.0","customModifiers":[{"key":"Nope","modifierName":""},
            {"key":"A","modifierName":"M"},{"key":"B","modifierName":"M"}]})"},
        {"custom-too-many", nullptr}, // generated below
        {"layers-not-array", R"({"version":"1.0","layers":{}})"},
        {"layer-missing-name", R"({"version":"1.0","layers":[{"trigger":"LALT","mappings":{}}]})"},
        {"layer-missing-trigger", R"({"version":"1.0","layers":[{"name":"x","mappings":{}}]})"},
        {"layer-missing-mappings", R"({"version":"1.0","layers":[{"name":"x","trigger":"LALT"}]})"},
        {"layer-trigger-array-and-triggers",
         R"({"version":"1.0","layers":[{"name":"x","trigger":["LALT","RALT"],
            "triggers":"LCTRL","mappings":{"A":"B"}}]})"},
        {"layer-empty-trigger-array",
         R"({"version":"1.0","layers":[{"name":"","trigger":[],"mappings":{}}]})"},
        {"layer-unknown-trigger",
         R"({"version":"1.0","layers":[{"name":"x","trigger":"NOPE","mappings":{}}]})"},
        {"layer-custom-trigger",
         R"({"version":"1.0","customModifiers":[{"key":"Space","modifierName":"SP"}],
            "layers":[{"name":"x","trigger":"SP","mappings":{"H":"Left"}}]})"},
        {"layer-unknown-mapping",
         R"({"version":"1.0","layers":[{"name":"x","trigger":"LALT",
            "mappings":{"Nope":"Nada"}}]})"},
        {"shiftmap-not-array",
         R"({"version":"1.0","layers":[{"name":"x","trigger":"LALT","mappings":{},
            "shiftMappings":{}}]})"},
        {"shiftmap-missing-output",
         R"({"version":"1.0","layers":[{"name":"x","trigger":"LALT","mappings":{},
            "shiftMappings":[{"key":"A"}]}]})"},
        {"shiftmap-unknown-names",
         R"({"version":"1.0","layers":[{"name":"x","trigger":"LALT","mappings":{},
            "shiftMappings":[{"key":"Nope","output":"Nada"}]}]})"},
        {"overrides-not-object", R"({"version":"1.0","platformOverrides":5})"},
        {"caps-flag", R"({"version":"1.0","disableCapsLock":true})"},
    };
}

std::string tooManyCustomModifiers() {
    nlohmann::json j = {{"version", "1.0"}, {"customModifiers", nlohmann::json::array()}};
    const char* keys[] = {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L",
                          "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X"};
    for (size_t i = 0; i < 24; ++i) {
        j["customModifiers"].push_back({{"key", keys[i]}, {"modifierName", "M" + std::to_string(i)}});
    }
    return j.dump();
}

std::string describeConfig(const JsonConfig& c) {
    std::ostringstream out;
    out << "remap=" << c.remapping.size() << " nomod=" << c.noModCombos.size()
        << " custom=" << c.customModifiers.size() << " layers=" << c.layers.size()
        << " caps=" << (c.disableCapsLock ? 1 : 0);
    for (const auto& layer : c.layers) {
        out << " [" << layer.name << " triggers=";
        for (const auto& t : layer.triggers) {
            out << t << ",";
        }
        out << " maps=" << layer.mappings.size() << " shift=" << layer.shiftMappings.size()
            << "]";
    }
    return out.str();
}

} // namespace

TEST(GoldenPipeline, KeyMatrixPerPlatformVariant) {
    const auto raw = loadRawConfig();
    for (const auto& variant : variants(raw)) {
        SCOPED_TRACE(variant);
        auto harness = PipelineHarness::fromConfigString(configVariant(raw, variant));
        expectGolden("matrix." + variant + ".txt", driveMatrix(harness));
    }
}

TEST(GoldenPipeline, ChordScriptsPerPlatformVariant) {
    const auto raw = loadRawConfig();
    for (const auto& variant : variants(raw)) {
        SCOPED_TRACE(variant);
        expectGolden("chords." + variant + ".txt", driveScripts(configVariant(raw, variant)));
    }
}

TEST(GoldenPipeline, BehaviorsPerPlatformVariant) {
    const auto raw = loadRawConfig();
    for (const auto& variant : variants(raw)) {
        SCOPED_TRACE(variant);
        const auto config = ConfigLoader::loadFromString(configVariant(raw, variant));
        expectGolden("behaviors." + variant + ".txt", behaviorLines(config));
    }
}

// The explicit platform parameter must reproduce exactly what the re-keyed
// override (the path the fixtures were recorded with) produces.
TEST(GoldenPipeline, ExplicitPlatformMatchesFixtures) {
    if (updatingGolden()) {
        GTEST_SKIP() << "fixtures are written by the re-keyed tests";
    }
    const std::pair<const char*, ConfigPlatform> platforms[] = {
        {"base", ConfigPlatform::None},
        {"linux", ConfigPlatform::Linux},
        {"mac", ConfigPlatform::Mac},
        {"windows", ConfigPlatform::Windows},
    };
    for (const auto& [variant, platform] : platforms) {
        SCOPED_TRACE(variant);
        const auto config = ConfigLoader::loadFromFile(KEYFLOW_CONFIG_PATH, platform);
        expectGolden(std::string("behaviors.") + variant + ".txt", behaviorLines(config));
        auto harness = PipelineHarness::fromConfig(config);
        expectGolden(std::string("matrix.") + variant + ".txt", driveMatrix(harness));
    }
}

TEST(GoldenPipeline, LoadAndValidateOutcomes) {
    std::vector<std::string> lines;
    for (const auto& c : validationCases()) {
        const std::string json = c.json != nullptr ? c.json : tooManyCustomModifiers();
        std::string line = std::string(c.name) + ": ";
        try {
            const auto config = ConfigLoader::loadFromString(json);
            const auto result = ConfigLoader::validate(config);
            std::vector<std::string> errors;
            for (const auto& [field, message] : result.errors) {
                errors.push_back("    " + field + " | " + message);
            }
            std::sort(errors.begin(), errors.end()); // map iteration order is not portable
            if (result.valid) {
                // Production only builds validated configs, so only record those.
                Pipeline pipeline;
                const bool built = ConfigBuilder::buildPipeline(config, pipeline);
                line += std::string("valid built=") + (built ? "1" : "0") + " processors=" +
                        std::to_string(pipeline.processorCount()) + " ";
            } else {
                line += "invalid ";
            }
            line += describeConfig(config);
            lines.push_back(line);
            lines.insert(lines.end(), errors.begin(), errors.end());
        } catch (const std::exception& e) {
            lines.push_back(line + "throw: " + e.what());
        }
    }
    expectGolden("validation.txt", lines);
}
