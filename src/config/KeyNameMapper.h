#pragma once

#include "../hardware/Scancodes.h"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace keyflow {

/**
 * @brief Maps between key names (strings) and scancodes (uint16_t)
 */
class KeyNameMapper {
  public:
    /**
     * @brief Convert key name to scancode
     * @param name Key name (e.g., "CapsLock", "A", "LeftCtrl")
     * @return Scancode if found, nullopt otherwise
     */
    [[nodiscard]] static std::optional<uint16_t> nameToScancode(std::string_view name) {
        static const std::unordered_map<std::string, uint16_t> map = createNameToScancodeMap();

        // In C++17, we need to convert string_view to string for lookup
        // TODO: In C++20, use transparent comparator for zero-copy lookup
        auto it = map.find(std::string(name));
        if (it != map.end()) {
            return it->second;
        }
        return std::nullopt;
    }

  private:
    /**
     * @brief Create name → scancode lookup map
     */
    static std::unordered_map<std::string, uint16_t> createNameToScancodeMap() {
        return {
            // Function keys
            {"Escape", SC_ESCAPE},
            {"F1", SC_F1},
            {"F2", SC_F2},
            {"F3", SC_F3},
            {"F4", SC_F4},
            {"F5", SC_F5},
            {"F6", SC_F6},
            {"F7", SC_F7},
            {"F8", SC_F8},
            {"F9", SC_F9},
            {"F10", SC_F10},
            {"F11", SC_F11},
            {"F12", SC_F12},

            // Number row
            {"Grave", SC_GRAVE},
            {"Backtick", SC_GRAVE},
            {"Tilde", SC_GRAVE},
            {"1", SC_1},
            {"2", SC_2},
            {"3", SC_3},
            {"4", SC_4},
            {"5", SC_5},
            {"6", SC_6},
            {"7", SC_7},
            {"8", SC_8},
            {"9", SC_9},
            {"0", SC_0},
            {"Minus", SC_MINUS},
            {"Equals", SC_EQUALS},
            {"Backspace", SC_BACKSPACE},

            // Top row (QWERTY)
            {"Tab", SC_TAB},
            {"Q", SC_Q},
            {"W", SC_W},
            {"E", SC_E},
            {"R", SC_R},
            {"T", SC_T},
            {"Y", SC_Y},
            {"U", SC_U},
            {"I", SC_I},
            {"O", SC_O},
            {"P", SC_P},
            {"LeftBracket", SC_LBRACKET},
            {"LBracket", SC_LBRACKET},
            {"RightBracket", SC_RBRACKET},
            {"RBracket", SC_RBRACKET},
            {"Backslash", SC_BACKSLASH},

            // Home row (ASDF)
            {"CapsLock", SC_CAPSLOCK},
            {"Caps", SC_CAPSLOCK},
            {"A", SC_A},
            {"S", SC_S},
            {"D", SC_D},
            {"F", SC_F},
            {"G", SC_G},
            {"H", SC_H},
            {"J", SC_J},
            {"K", SC_K},
            {"L", SC_L},
            {"Semicolon", SC_SEMICOLON},
            {"Apostrophe", SC_APOSTROPHE},
            {"Quote", SC_APOSTROPHE},
            {"Enter", SC_ENTER},
            {"Return", SC_ENTER},

            // Bottom row (ZXCV)
            {"LeftShift", SC_LSHIFT},
            {"LShift", SC_LSHIFT},
            {"Z", SC_Z},
            {"X", SC_X},
            {"C", SC_C},
            {"V", SC_V},
            {"B", SC_B},
            {"N", SC_N},
            {"M", SC_M},
            {"Comma", SC_COMMA},
            {"Period", SC_PERIOD},
            {"Slash", SC_SLASH},
            {"RightShift", SC_RSHIFT},
            {"RShift", SC_RSHIFT},

            // Bottom row modifiers
            {"LeftCtrl", SC_LCTRL},
            {"LCtrl", SC_LCTRL},
            {"LeftWin", SC_LWIN},
            {"LWin", SC_LWIN},
            {"LeftSuper", SC_LWIN},
            {"LeftAlt", SC_LALT},
            {"LAlt", SC_LALT},
            {"LALT", SC_LALT},
            {"Space", SC_SPACE},
            {"RightAlt", SC_RALT},
            {"RAlt", SC_RALT},
            {"RALT", SC_RALT},
            {"RightWin", SC_RWIN},
            {"RWin", SC_RWIN},
            {"RightSuper", SC_RWIN},
            {"Apps", SC_APPS},
            {"Menu", SC_APPS},
            {"RightCtrl", SC_RCTRL},
            {"RCtrl", SC_RCTRL},

            // Navigation cluster
            {"Insert", SC_INSERT},
            {"Delete", SC_DELETE},
            {"Home", SC_HOME},
            {"End", SC_END},
            {"PageUp", SC_PAGEUP},
            {"PageDown", SC_PAGEDOWN},

            // Arrow keys
            {"Up", SC_UP},
            {"Down", SC_DOWN},
            {"Left", SC_LEFT},
            {"Right", SC_RIGHT},

            // Special keys
            {"PrintScreen", SC_PRINTSCREEN},
            {"Print", SC_PRINTSCREEN},
            {"ScrollLock", SC_SCROLLLOCK},
            {"Pause", SC_PAUSE},

            // Numpad
            {"NumLock", SC_NUMLOCK},
            {"KP_Slash", SC_KP_SLASH},
            {"KP_Asterisk", SC_KP_ASTERISK},
            {"KP_Minus", SC_KP_MINUS},
            {"KP_Plus", SC_KP_PLUS},
            {"KP_Enter", SC_KP_ENTER},
            {"KP_Period", SC_KP_PERIOD},
            {"KP_0", SC_KP_0},
            {"KP_1", SC_KP_1},
            {"KP_2", SC_KP_2},
            {"KP_3", SC_KP_3},
            {"KP_4", SC_KP_4},
            {"KP_5", SC_KP_5},
            {"KP_6", SC_KP_6},
            {"KP_7", SC_KP_7},
            {"KP_8", SC_KP_8},
            {"KP_9", SC_KP_9},

            // Multimedia
            {"VolumeMute", SC_VOLUME_MUTE},
            {"VolumeDown", SC_VOLUME_DOWN},
            {"VolumeUp", SC_VOLUME_UP},
            {"MediaNext", SC_MEDIA_NEXT},
            {"MediaPrev", SC_MEDIA_PREV},
            {"MediaStop", SC_MEDIA_STOP},
            {"MediaPlay", SC_MEDIA_PLAY},

            // Browser keys
            {"BrowserBack", SC_BROWSER_BACK},
            {"BrowserForward", SC_BROWSER_FORWARD},
            {"BrowserRefresh", SC_BROWSER_REFRESH},
            {"BrowserStop", SC_BROWSER_STOP},
            {"BrowserSearch", SC_BROWSER_SEARCH},
            {"BrowserFavorites", SC_BROWSER_FAVORITES},
            {"BrowserHome", SC_BROWSER_HOME},

            // Special values
            {"NOP", SC_NOP},
            {"Nop", SC_NOP},
            {"None", SC_NOP},
        };
    }
};

} // namespace keyflow
