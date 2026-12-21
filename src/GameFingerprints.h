#pragma once

// The game code this plugin depends on, one row per supported build of the
// game: the Address Library IDs, each range's length and the FNV-1a 64-bit
// hash of its bytes. AE 1.6.1170 and AE 1.7.104 (Steam) were read from the running
// game's decrypted code on 2026-12-15. SE 1.5.97 was read on 2026-12-16 from
// SkyrimSE.exe 1.5.97.0 itself: its code section, decrypted in memory from
// the Steam wrapper (the key is in the wrapper's header), with the IDs from
// the SE Address Library (version-1-5-97-0.bin). Install() hashes the live
// code and installs only if every check matches. The ranges hold no absolute
// addresses (every operand is RIP-relative, register-relative or an immediate;
// the exe has no relocation in them), so the hashes are the same wherever the
// game is loaded; they differ between builds whenever a call or data target
// moved.
//
// The notes below are AE 1.6.1170's. On AE 1.7.104 the read is byte for byte
// the same code (same hash), and the update has the same layout (count = 10 at
// +0x23, device at +0x70, records at +0x78, the call at +0xA1, key tables at
// +0x268, no key-code check); only its RIP-relative global at +0x92 and the
// call's displacement differ, so its hash does.
//
// GOG AE 1.6.1179 was read on 2026-12-19 from its SkyrimSE.exe on disk (no
// Steam wrapper), with the IDs from versionlib-1-6-1179-0.bin. Same IDs as
// 1.6.1170. The read is byte for byte the same code (same hash). The update
// is 1.6.1170's code placed differently: with its RIP-relative global (ID
// 403554, operand at +0x94) and the call at +0xA1 pointed back at 1.6.1170's
// addresses, its bytes hash to 1.6.1170's value, so only its own hash differs.
//
// GOG AE 1.6.659 (an experimental build for a GOG install downgraded to it)
// was read on 2026-12-21 from its SkyrimSE.exe on disk (file version
// 1.6.659.0, no Steam wrapper), with the IDs from versionlib-1-6-659-0.bin.
// Same IDs as 1.6.1170. The read is byte for byte the same code (same hash).
// The update's first 0xA6 bytes are 1.6.1170's code placed differently: with
// the global at +0x94 (ID 403554) and the call at +0xA1 (to 68678) pointed
// back at 1.6.1170's addresses, they hash to 1.6.1170's value. Past them, the
// whole of Process (0x403 bytes) is 1.6.1179's instruction for instruction
// once calls and data are named by ID; only its switch table's image-relative
// entries differ. So the record loop and the key tables are where 1.6.1170
// has them.
//
// On SE 1.5.97 the read is ID 67376 and BSWin32KeyboardDevice::Process is
// ID 67472 (slot 2 of the class's vtable, SE ID 285449). The read is byte for
// byte AE's (same hash): no device returns with the count untouched, and
// GetDeviceData's result isn't checked. Process has the same layout as AE's
// with the count store 2 bytes later: count = 10 at +0x25, rdx = [this+0x70],
// r9 = this+0x78, the call at +0xA1, then each record's key code
// [this + 0x78 + i*0x18] indexes [this + 0x268] with no check. Its global at
// +0x92 and the call's displacement differ, so its hash does. 67472 is the
// only caller of 67376 (one rel32 call in the whole code section, no pointer).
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

    // Address Library IDs: the same on every AE build; SE has its own.
    inline constexpr std::uint64_t kAEFetchId = 68678;
    inline constexpr std::uint64_t kAEProcessId = 68782;
    inline constexpr std::uint64_t kSEFetchId = 67376;
    inline constexpr std::uint64_t kSEProcessId = 67472;

    // SKSE's runtime type, the low nibble of the version SKSE packs and compares exactly: 0 for the
    // Steam builds, 1 for GOG. GOG's SKSE reports 1.6.1179 as 1.6.1179.1 (010649B1), although the
    // exe's own file version, which picks the Address Library file, is 1.6.1179.0. GOG's SKSE 2.2.3
    // is expected to report 1.6.659 the same way, as 1.6.659.1 (01062931).
    inline constexpr std::uint16_t kSteam = 0;
    inline constexpr std::uint16_t kGOG = 1;

    struct Build
    {
        std::uint16_t major, minor, patch;  // the game's version
        std::uint16_t type;                 // SKSE's runtime type: kSteam or kGOG
        const char*   name;                 // for the log: "SE 1.5.97", "AE 1.6.1170"
        std::uint64_t fetchId;              // the keyboard read
        std::uint64_t processId;            // BSWin32KeyboardDevice::Process, its only caller
        Fingerprint   fetch;                // the read, all of it
        Fingerprint   processStart;         // Process, up to and including the call to the read
        std::size_t   processCallFetch;     // where in Process that call is
    };

    inline constexpr Build kBuilds[] = {
        { 1, 5, 97, kSteam, "SE 1.5.97", kSEFetchId, kSEProcessId, { 0x7E, 0x1ED33437ACCB6088 }, { 0xA6, 0xD6A04AFD83048273 }, 0xA1 },
        { 1, 6, 1170, kSteam, "AE 1.6.1170", kAEFetchId, kAEProcessId, { 0x7E, 0x1ED33437ACCB6088 }, { 0xA6, 0x7D6240A7C28017B2 }, 0xA1 },
        { 1, 6, 659, kGOG, "AE 1.6.659", kAEFetchId, kAEProcessId, { 0x7E, 0x1ED33437ACCB6088 }, { 0xA6, 0xB448FFA49C4677CE }, 0xA1 },
        { 1, 6, 1179, kGOG, "AE 1.6.1179", kAEFetchId, kAEProcessId, { 0x7E, 0x1ED33437ACCB6088 }, { 0xA6, 0x38A7841C1803B3C1 }, 0xA1 },
        { 1, 7, 104, kSteam, "AE 1.7.104", kAEFetchId, kAEProcessId, { 0x7E, 0x1ED33437ACCB6088 }, { 0xA6, 0x3BA2D36D1EEECF54 }, 0xA1 },
    };

    // The row for a game version, or null if this plugin doesn't know it.
    [[nodiscard]] constexpr const Build* FindBuild(std::uint16_t a_major, std::uint16_t a_minor, std::uint16_t a_patch) noexcept
    {
        for (const auto& build : kBuilds) {
            if (build.major == a_major && build.minor == a_minor && build.patch == a_patch) {
                return &build;
            }
        }
        return nullptr;
    }

    // The row for the version SKSE reports (major, minor, patch, runtime type), or null: the type
    // must match too, so 1.6.1179 is GOG's 1.6.1179.1 only.
    [[nodiscard]] constexpr const Build* FindRuntime(std::uint16_t a_major, std::uint16_t a_minor, std::uint16_t a_patch,
                                                     std::uint16_t a_type) noexcept
    {
        const auto* build = FindBuild(a_major, a_minor, a_patch);
        return build && build->type == a_type ? build : nullptr;
    }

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
