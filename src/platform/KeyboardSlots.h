#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace keyflow {

// Compares successive snapshots of the capture driver's fixed keyboard slots to
// find keyboards that were plugged in, unplugged, or never given a slot.
class KeyboardSlots {
  public:
    static constexpr size_t COUNT = 10;
    // Hardware id per slot; empty means no keyboard is attached to it.
    using Ids = std::array<std::wstring, COUNT>;

    struct Change {
        std::vector<uint16_t> disconnected; // 1-based slots
        bool attached = false;
        // Connected keyboards without a slot. Non-zero only when newly reported.
        size_t unreachable = 0;
    };

    // `connected` is the number of keyboards the OS reports as present.
    [[nodiscard]] Change update(Ids ids, size_t connected) {
        Change change;
        size_t occupied = 0;
        for (size_t index = 0; index < COUNT; ++index) {
            const bool SAME = ids[index] == ids_[index];
            if (!SAME && !ids_[index].empty())
                change.disconnected.push_back(static_cast<uint16_t>(index + 1));
            if (!SAME && !ids[index].empty())
                change.attached = true;
            if (!ids[index].empty())
                ++occupied;
        }
        ids_ = std::move(ids);

        // The OS and the driver update separately while a keyboard is being
        // plugged in, so only believe a shortfall seen twice in a row.
        const size_t MISSING = connected > occupied ? connected - occupied : 0;
        const size_t CONFIRMED = MISSING < previousMissing_ ? MISSING : previousMissing_;
        previousMissing_ = MISSING;
        if (CONFIRMED > reported_)
            change.unreachable = CONFIRMED;
        if (CONFIRMED > reported_ || MISSING < reported_)
            reported_ = CONFIRMED;
        return change;
    }

  private:
    Ids ids_;
    size_t previousMissing_ = 0;
    size_t reported_ = 0;
};

} // namespace keyflow
