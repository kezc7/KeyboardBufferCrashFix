#pragma once

// The keyboard's DirectInput read (ID 68678 on AE, 67376 on SE 1.5.97), done the same way
// as the game, with one difference: the game trusts the record count only when
// DirectInput says the read worked.
//
// The game's version (GameFingerprints.h has the evidence):
//   no device: return, leaving the count as the caller set it;
//   Acquire() fails: count = 0, return;
//   Poll(), then GetDeviceData(0x18, buffer, &count, 0), and its result is ignored.
//
// Its caller, BSWin32KeyboardDevice::Process (AE 68782, SE 67472), sets the count to 10,
// the size of its record buffer, before the read, and afterwards uses each
// record's key code as an index into its 256-byte key tables. When the read
// returns no records -- no device, or GetDeviceData failing, as it does while
// the window is being activated -- the count stays 10 and Process reads ten old
// or never-written records as key presses. A record that was never written
// holds heap garbage, and the index into the key table reads far outside it:
// the crash of 2026-12-15 (SkyrimSE+0xCDE0A2, key code 0xF0ED4CBE).
//
// This file needs no game and no CommonLib, so tests/fetchtest.cpp runs it
// against a fake device.

#include <cstddef>
#include <cstdint>

namespace kbcf
{
    // DIDEVICEOBJECTDATA on x64: 0x18 bytes, the key code (DIK_*) first.
    struct Record
    {
        std::uint32_t offset;  // the key code
        std::uint32_t data;    // 0x80 set when down
        std::uint32_t timeStamp;
        std::uint32_t sequence;
        std::uint64_t appData;
    };
    static_assert(sizeof(Record) == 0x18);

    // The key tables the records index are 256 bytes.
    inline constexpr std::uint32_t kKeyCount = 0x100;

    // IDirectInputDevice8 slots the read uses (all COM calls: this first).
    inline constexpr std::size_t kAcquireSlot = 7;
    inline constexpr std::size_t kPollSlot = 25;
    inline constexpr std::size_t kGetDeviceDataSlot = 10;

    using AcquireFn = long (*)(void*);
    using PollFn = long (*)(void*);
    using GetDeviceDataFn = long (*)(void*, std::uint32_t, Record*, std::uint32_t*, std::uint32_t);

    enum class Outcome
    {
        kRead,           // DirectInput's records, as the game would have them
        kNoDevice,       // the game would have kept the caller's count
        kAcquireFailed,  // the game does the same (count 0)
        kReadFailed,     // the game would have kept the caller's count
    };

    struct Result
    {
        Outcome       outcome;
        long          hr;       // Acquire's or GetDeviceData's result
        std::uint32_t asked;    // the caller's count: the buffer's size
        std::uint32_t got;      // records handed back
        std::uint32_t dropped;  // records whose key code was out of range (never seen; checked anyway)
    };

    [[nodiscard]] inline bool Succeeded(long a_hr) noexcept { return a_hr >= 0; }

    inline Result Fetch(void* a_device, std::uint32_t* a_count, Record* a_buffer) noexcept
    {
        const std::uint32_t asked = a_count ? *a_count : 0;
        if (!a_count) {
            return { Outcome::kNoDevice, 0, 0, 0, 0 };
        }
        if (!a_device) {
            *a_count = 0;
            return { Outcome::kNoDevice, 0, asked, 0, 0 };
        }
        auto** vtable = *static_cast<void***>(a_device);

        // As the game: S_OK and S_FALSE (already acquired) both go on.
        const long acquired = reinterpret_cast<AcquireFn>(vtable[kAcquireSlot])(a_device);
        if (static_cast<std::uint32_t>(acquired) > 1) {
            *a_count = 0;
            return { Outcome::kAcquireFailed, acquired, asked, 0, 0 };
        }
        reinterpret_cast<PollFn>(vtable[kPollSlot])(a_device);

        std::uint32_t count = asked;
        const long read = reinterpret_cast<GetDeviceDataFn>(vtable[kGetDeviceDataSlot])(a_device, sizeof(Record), a_buffer, &count, 0);
        if (!Succeeded(read)) {
            *a_count = 0;
            return { Outcome::kReadFailed, read, asked, 0, 0 };
        }
        if (count > asked) {
            count = asked;
        }
        // Keep only records the key tables can hold, in order.
        std::uint32_t kept = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (a_buffer[i].offset < kKeyCount) {
                if (kept != i) {
                    a_buffer[kept] = a_buffer[i];
                }
                ++kept;
            }
        }
        *a_count = kept;
        return { Outcome::kRead, read, asked, kept, count - kept };
    }
}
