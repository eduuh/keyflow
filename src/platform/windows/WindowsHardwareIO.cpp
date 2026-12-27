#include "WindowsHardwareIO.h"

#include "app/DebugLog.h"
#include "interception.h"

// clang-format off
#include <windows.h>
#include <initguid.h>
#include <cfgmgr32.h>
#include <ntddkbd.h>
// clang-format on

#include <cwchar>
#include <iostream>
#include <string>

namespace keyflow {

static_assert(KeyboardSlots::COUNT == INTERCEPTION_MAX_KEYBOARD);

namespace {

std::wstring hardwareId(InterceptionContext context, InterceptionDevice device) {
    std::array<wchar_t, 512> buffer{};
    // Leave room for a terminator: the id is a REG_MULTI_SZ and may be truncated.
    const auto SIZE = static_cast<unsigned int>((buffer.size() - 1) * sizeof(wchar_t));
    if (interception_get_hardware_id(context, device, buffer.data(), SIZE) == 0)
        return {};
    return buffer.data();
}

// Counts keyboards Windows considers present. Raw Input is no substitute: it omits
// keyboards the Interception driver gave no slot, which are the ones to detect.
size_t connectedKeyboards() {
    GUID keyboardClass = GUID_DEVINTERFACE_KEYBOARD;
    ULONG length = 0;
    if (CM_Get_Device_Interface_List_SizeW(&length, &keyboardClass, nullptr,
                                           CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS)
        return 0;
    std::vector<wchar_t> names(length);
    if (length == 0 ||
        CM_Get_Device_Interface_ListW(&keyboardClass, nullptr, names.data(), length,
                                      CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS)
        return 0;
    size_t count = 0;
    for (const wchar_t* name = names.data(); *name != L'\0'; name += std::wcslen(name) + 1)
        ++count;
    return count;
}

} // namespace

void WindowsHardwareIO::applyFilter() noexcept {
    interception_set_filter(context_, interception_is_keyboard,
                            INTERCEPTION_FILTER_KEY_DOWN | INTERCEPTION_FILTER_KEY_UP |
                                INTERCEPTION_FILTER_KEY_E0 | INTERCEPTION_FILTER_KEY_E1);
}

bool WindowsHardwareIO::isAttached(int device) const noexcept {
    return interception_is_keyboard(device) &&
           attached_[static_cast<size_t>(device - INTERCEPTION_KEYBOARD(0))];
}

void WindowsHardwareIO::pollKeyboards() noexcept {
    const auto NOW = std::chrono::steady_clock::now();
    if (NOW < nextPoll_)
        return;
    nextPoll_ = NOW + std::chrono::seconds(1);
    try {
        KeyboardSlots::Ids ids;
        for (size_t index = 0; index < ids.size(); ++index) {
            ids[index] = hardwareId(context_, INTERCEPTION_KEYBOARD(static_cast<int>(index)));
            attached_[index] = !ids[index].empty();
        }
        const auto CHANGE = slots_.update(std::move(ids), connectedKeyboards());
        disconnected_.insert(disconnected_.end(), CHANGE.disconnected.begin(),
                             CHANGE.disconnected.end());
        if (CHANGE.unreachable != 0)
            unreachable_ = CHANGE.unreachable;
        if (CHANGE.attached)
            applyFilter();
    } catch (...) {
        DEBUG_LOG("[HardwareIO] Keyboard poll failed\n");
    }
}

bool WindowsHardwareIO::initialize() noexcept {
    if (initialized_)
        return true;

    context_ = interception_create_context();
    if (!context_) {
        std::cerr << "[HardwareIO] Failed to create Interception context\n";
        return false;
    }

    applyFilter();
    nextPoll_ = {};
    pollKeyboards();

    initialized_ = true;
    failed_ = false;
    DEBUG_LOG("[HardwareIO] Initialized\n");
    return true;
}

void WindowsHardwareIO::shutdown() noexcept {
    if (context_) {
        interception_destroy_context(context_);
        context_ = nullptr;
    }
    initialized_ = false;
    DEBUG_LOG("[HardwareIO] Shutdown\n");
}

std::optional<KeyEvent> WindowsHardwareIO::waitForKey(int timeoutMS) noexcept {
    if (!initialized_ || !context_)
        return std::nullopt;

    InterceptionDevice device = 0;
    InterceptionStroke stroke;

    if (timeoutMS > 0) {
        device = interception_wait_with_timeout(context_, timeoutMS);
        if (!device) {
            // Only look for hotplug while idle, so it never delays a keystroke.
            pollKeyboards();
            return std::nullopt;
        }
    } else {
        device = interception_wait(context_);
    }

    int received = interception_receive(context_, device, &stroke, 1);
    if (received <= 0)
        return std::nullopt;

    currentDevice_.store(device, std::memory_order_relaxed);
    if (interception_is_keyboard(device))
        attached_[static_cast<size_t>(device - INTERCEPTION_KEYBOARD(0))] = true;

    auto* keyStroke = reinterpret_cast<InterceptionKeyStroke*>(&stroke);
    uint16_t scancode = keyStroke->code;
    bool isDown = !(keyStroke->state & INTERCEPTION_KEY_UP);

    if (keyStroke->state & INTERCEPTION_KEY_E0)
        scancode |= 0xE000;
    if (keyStroke->state & INTERCEPTION_KEY_E1)
        scancode |= 0xE100;

    return KeyEvent(scancode, isDown ? KeyAction::Press : KeyAction::Release,
                    static_cast<uint16_t>(device));
}

void WindowsHardwareIO::sendKey(uint16_t scancode, bool isDown) noexcept {
    (void)sendEvent(KeyEvent(scancode, isDown));
}

bool WindowsHardwareIO::sendEvent(const KeyEvent& event) noexcept {
    const int device =
        event.source != 0 ? event.source : currentDevice_.load(std::memory_order_relaxed);
    if (!initialized_ || context_ == nullptr || device == 0) {
        return false;
    }

    if (isAttached(device)) {
        if (sendTo(device, event))
            return true;
        try {
            if (!hardwareId(context_, device).empty()) {
                failed_ = true;
                return false;
            }
        } catch (...) {
            failed_ = true;
            return false;
        }
        attached_[static_cast<size_t>(device - INTERCEPTION_KEYBOARD(0))] = false;
    }

    // The keyboard was unplugged. Key state is shared across keyboards, so any
    // other one can deliver this event; with none left there is nothing to do.
    for (int index = 0; index < INTERCEPTION_MAX_KEYBOARD; ++index) {
        const int OTHER = INTERCEPTION_KEYBOARD(index);
        if (OTHER != device && isAttached(OTHER) && sendTo(OTHER, event))
            break;
    }
    return true;
}

bool WindowsHardwareIO::sendTo(int device, const KeyEvent& event) noexcept {
    InterceptionKeyStroke stroke = {};
    uint16_t baseScancode = event.scancode & 0x00FF;
    bool isE0 = (event.scancode & 0xFF00) == 0xE000;
    bool isE1 = (event.scancode & 0xFF00) == 0xE100;

    stroke.code = baseScancode;
    stroke.state = event.isDown ? 0 : INTERCEPTION_KEY_UP;
    if (isE0)
        stroke.state |= INTERCEPTION_KEY_E0;
    if (isE1)
        stroke.state |= INTERCEPTION_KEY_E1;

    return interception_send(context_, device, reinterpret_cast<InterceptionStroke*>(&stroke), 1) ==
           1;
}

} // namespace keyflow
