// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <atomic>
#include <cstdlib>
#include <mutex>

#include <fmt/format.h>

#include "common/logging.h"

namespace VideoCommon::GpuAddressProbe {

/// EDEN_NX2_GPU_ADDRESS_PROBE=1: keeps the host device range of every buffer the renderer creates,
/// so a device fault's address can be compared with what was ever allocated. A fault address that
/// was never a buffer, and lies past the end of the device heap, names a garbage descriptor index:
/// the shader read descriptor bytes and used them as a buffer address (Kirby Air Riders).
inline const bool g_enabled = std::getenv("EDEN_NX2_GPU_ADDRESS_PROBE") != nullptr;

struct Range {
    u64 address{};
    u64 size{};
    u64 guest{};
};

/// The most recent creations, not every live buffer: a probe, not an allocator.
constexpr size_t MaxRanges = 4096;

inline std::mutex g_mutex;
inline std::array<Range, MaxRanges> g_ranges{};
inline std::atomic<u32> g_next{};

inline void Add(u64 address, u64 size, u64 guest) {
    if (!g_enabled || address == 0 || size == 0) {
        return;
    }
    const std::scoped_lock lock{g_mutex};
    g_ranges[g_next.fetch_add(1, std::memory_order_relaxed) % MaxRanges] =
        Range{address, size, guest};
}

/// Logs once when buffers carry no device address, so a probe that sees no ranges says why.
inline void NoteUnsupported() {
    static std::atomic<bool> logged{};
    if (!g_enabled || logged.exchange(true)) {
        return;
    }
    LOG_CRITICAL(Render_Vulkan,
                 "GPU address probe: buffers carry no device address on this device, so the fault "
                 "address cannot be compared with them");
}

/// Logs the ranges that hold `fault`, or the ones closest below it when none does.
inline void DumpNear(u64 fault) {
    if (!g_enabled || fault < 0x1000) {
        return;
    }
    const std::scoped_lock lock{g_mutex};
    const u32 count{g_next.load(std::memory_order_relaxed)};
    const size_t live{count < MaxRanges ? count : MaxRanges};
    Range containing{};
    bool holds{false};
    std::array<Range, 8> nearest{};
    for (size_t i = 0; i < live; ++i) {
        const Range& range{g_ranges[i]};
        if (range.address == 0) {
            continue;
        }
        if (fault >= range.address && fault < range.address + range.size) {
            containing = range;
            holds = true;
            continue;
        }
        if (range.address >= fault) {
            continue;
        }
        // Keep the eight highest ranges below the fault, closest last.
        for (size_t slot = 0; slot < nearest.size(); ++slot) {
            if (nearest[slot].address < range.address) {
                for (size_t move = nearest.size() - 1; move > slot; --move) {
                    nearest[move] = nearest[move - 1];
                }
                nearest[slot] = range;
                break;
            }
        }
    }
    LOG_CRITICAL(Render_Vulkan,
                 "GPU address probe: fault {:#x} {}, {} ranges kept", fault,
                 holds ? fmt::format("inside a buffer at {:#x} size {:#x} (guest {:#x})",
                                     containing.address, containing.size, containing.guest)
                       : "inside no buffer",
                 live);
    for (const Range& range : nearest) {
        if (range.size == 0) {
            continue;
        }
        LOG_CRITICAL(Render_Vulkan,
                     "GPU address probe:   {:#x}+{:#x} (guest {:#x}) ends {:#x} before the fault",
                     range.address, range.size, range.guest, fault - (range.address + range.size));
    }
}

} // namespace VideoCommon::GpuAddressProbe