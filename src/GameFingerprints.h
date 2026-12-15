#pragma once

// The game code this plugin depends on, one row per supported build of the
// game: each range's length and the FNV-1a 64-bit hash of its bytes, read
// from the running game's decrypted code (AE 1.6.1170 on 2026-12-15, AE
// 1.7.104 on 2026-12-15). Install() hashes the live code and installs only if
// every check matches. The ranges hold no absolute addresses (every operand is
// RIP-relative, register-relative or an immediate), so the hashes are the same
// wherever the game is loaded; they differ between builds whenever a call or
// data target moved.
//
// The notes below are AE 1.6.1170's. On AE 1.7.104 the read is byte for byte
// the same code (same hash), and the update has the same layout (count = 10 at
// +0x23, device at +0x70, records at +0x78, the call at +0xA1, key tables at
// +0x268, no key-code check); only its RIP-relative global at +0x92 and the
// call's displacement differ, so its hash does.
//
// The keyboard read, ID 68678 (0x7E bytes, ends in ret):
//   test rdx,rdx / je ret                   no device: return, count untouched
//   call [vtable+0x38]   (Acquire)          eax > 1: if count, *count = 0; return
//   call [vtable+0xC8]   (Poll)
//   call [vtable+0x50]   (GetDeviceData)    edx = 0x18, r8 = buffer, r9 = count, flags 0;
//                                           result not checked
//   Arguments: rcx unused, rdx = the device, r8 = &count, r9 = the buffer.
//
// BSWin32KeyboardDevice::Process, ID 68782 (its first 0xA6 bytes):
//   +0x23  mov dword ptr [count], 10        the buffer's size, set before the read
//   +0xA1  call 68678                       rdx = [this+0x70], r8 = &count, r9 = this+0x78
//   then for each record: key code = [this + 0x78 + i*0x18], key state =
//   [this + 0x268 + key code] -- with no check that the key code is below 0x100.
// It is the only caller of 68678 in the game.

#include <cstddef>
#include <cstdint>

namespace kbcf::code
{
    struct Fingerprint
    {
        std::size_t   size;
        std::uint64_t hash;  // FNV-1a 64 of the bytes
    };

    // Address Library IDs: the same on every AE build.
    inline constexpr std::uint64_t kFetchId = 68678;
    inline constexpr std::uint64_t kProcessId = 68782;

    struct Build
    {
        std::uint16_t major, minor, patch;  // the game's version
        Fingerprint   fetch;                // ID 68678, all of it
        Fingerprint   processStart;         // ID 68782, up to and including the call to 68678
        std::size_t   processCallFetch;     // where in 68782 that call is
    };

    inline constexpr Build kBuilds[] = {
        { 1, 6, 1170, { 0x7E, 0x1ED33437ACCB6088 }, { 0xA6, 0x7D6240A7C28017B2 }, 0xA1 },
        { 1, 7, 104, { 0x7E, 0x1ED33437ACCB6088 }, { 0xA6, 0x3BA2D36D1EEECF54 }, 0xA1 },
    };

    // BSWin32KeyboardDevice layout the read serves: the device pointer and the
    // record buffer, 10 records ending where the key tables start.
    inline constexpr std::size_t kDeviceOffset = 0x70;
    inline constexpr std::size_t kBufferOffset = 0x78;
    inline constexpr std::size_t kBufferRecords = 10;

    [[nodiscard]] constexpr std::uint64_t Fnv1a64(const std::uint8_t* a_bytes, std::size_t a_size) noexcept
    {
        std::uint64_t hash = 0xCBF29CE484222325;
        for (std::size_t i = 0; i < a_size; ++i) {
            hash ^= a_bytes[i];
            hash *= 0x100000001B3;
        }
        return hash;
    }

    [[nodiscard]] inline bool Matches(std::uintptr_t a_address, const Fingerprint& a_fingerprint) noexcept
    {
        return Fnv1a64(reinterpret_cast<const std::uint8_t*>(a_address), a_fingerprint.size) == a_fingerprint.hash;
    }
}
