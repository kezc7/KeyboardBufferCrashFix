// The keyboard read (src/KeyboardFetch.h) against a fake DirectInput device,
// the fingerprint hash against known values, and the fingerprint table. No game needed:
//   xmake build fetchtest  then  xmake run fetchtest

#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>

#include "GameFingerprints.h"
#include "KeyboardFetch.h"

namespace
{
    int g_failures = 0;

    void Expect(bool a_ok, const char* a_what)
    {
        std::printf("%s  %s\n", a_ok ? "PASS" : "FAIL", a_what);
        if (!a_ok) {
            ++g_failures;
        }
    }

    // A device with the three slots the read uses; the rest stay null.
    struct FakeDevice
    {
        void**        vtable;
        long          acquire = 0;
        long          read = 0;
        std::uint32_t records = 0;          // how many it hands back on success
        std::uint32_t firstKey = 0x1E;      // DIK_A
        bool          touchCountOnFail = false;
        int           acquires = 0, polls = 0, reads = 0;
        std::uint32_t askedSize = 0;
    };

    long Acquire(void* a_self)
    {
        auto* d = static_cast<FakeDevice*>(a_self);
        ++d->acquires;
        return d->acquire;
    }

    long Poll(void* a_self)
    {
        ++static_cast<FakeDevice*>(a_self)->polls;
        return 1;  // DI_NOEFFECT: a keyboard isn't polled
    }

    long GetDeviceData(void* a_self, std::uint32_t a_size, kbcf::Record* a_buffer, std::uint32_t* a_count, std::uint32_t)
    {
        auto* d = static_cast<FakeDevice*>(a_self);
        ++d->reads;
        d->askedSize = a_size;
        if (d->read < 0) {
            if (d->touchCountOnFail) {
                *a_count = 0;
            }
            return d->read;  // the count left as it was: what the crash needed
        }
        const auto n = d->records < *a_count ? d->records : *a_count;
        for (std::uint32_t i = 0; i < n; ++i) {
            a_buffer[i] = { d->firstKey + i, 0x80, 1000 + i, i, 0 };
        }
        *a_count = n;
        return d->read;
    }

    void* g_vtable[26] = {};

    FakeDevice MakeDevice()
    {
        g_vtable[kbcf::kAcquireSlot] = reinterpret_cast<void*>(&Acquire);
        g_vtable[kbcf::kPollSlot] = reinterpret_cast<void*>(&Poll);
        g_vtable[kbcf::kGetDeviceDataSlot] = reinterpret_cast<void*>(&GetDeviceData);
        FakeDevice device{};
        device.vtable = g_vtable;
        return device;
    }

    // The buffer as the game's: ten records, old garbage in all of them.
    struct Buffer
    {
        kbcf::Record records[10];
        Buffer()
        {
            for (auto& r : records) {
                r = { 0xF0ED4CBE, 0x12345678, 0, 0, 0 };
            }
        }
    };

    constexpr long kInputLost = static_cast<long>(0x8007001E);    // DIERR_INPUTLOST
    constexpr long kNotAcquired = static_cast<long>(0x8007000C);  // DIERR_NOTACQUIRED
    constexpr long kBufferOverflow = 1;                           // DI_BUFFEROVERFLOW: success
}

int main()
{
    {
        auto device = MakeDevice();
        device.records = 3;
        Buffer buffer;
        std::uint32_t count = 10;
        const auto r = kbcf::Fetch(&device, &count, buffer.records);
        Expect(r.outcome == kbcf::Outcome::kRead && count == 3, "a normal read hands back DirectInput's 3 records");
        Expect(buffer.records[0].offset == 0x1E && buffer.records[2].offset == 0x20, "the records are DirectInput's, in order");
        Expect(device.acquires == 1 && device.polls == 1 && device.reads == 1, "Acquire, Poll, GetDeviceData once each, as the game");
        Expect(device.askedSize == 0x18, "asks for 0x18-byte records, as the game");
    }
    {
        auto device = MakeDevice();
        device.read = kInputLost;
        Buffer buffer;
        std::uint32_t count = 10;
        const auto r = kbcf::Fetch(&device, &count, buffer.records);
        Expect(r.outcome == kbcf::Outcome::kReadFailed && count == 0, "a failed read that leaves the count at 10 gives no keys (the crash case)");
        Expect(r.asked == 10 && r.hr == kInputLost, "and reports what the game would have read");
    }
    {
        auto device = MakeDevice();
        device.read = kNotAcquired;
        device.touchCountOnFail = true;
        Buffer buffer;
        std::uint32_t count = 10;
        const auto r = kbcf::Fetch(&device, &count, buffer.records);
        Expect(r.outcome == kbcf::Outcome::kReadFailed && count == 0, "a failed read that zeroes the count still gives no keys");
    }
    {
        Buffer buffer;
        std::uint32_t count = 10;
        const auto r = kbcf::Fetch(nullptr, &count, buffer.records);
        Expect(r.outcome == kbcf::Outcome::kNoDevice && count == 0, "no device gives no keys (the game kept the count at 10)");
    }
    {
        auto device = MakeDevice();
        device.acquire = kNotAcquired;
        Buffer buffer;
        std::uint32_t count = 10;
        const auto r = kbcf::Fetch(&device, &count, buffer.records);
        Expect(r.outcome == kbcf::Outcome::kAcquireFailed && count == 0 && device.reads == 0, "a failed Acquire gives no keys and no read, as the game");
    }
    {
        auto device = MakeDevice();
        device.acquire = 1;  // S_FALSE: already acquired
        device.records = 2;
        Buffer buffer;
        std::uint32_t count = 10;
        const auto r = kbcf::Fetch(&device, &count, buffer.records);
        Expect(r.outcome == kbcf::Outcome::kRead && count == 2, "already acquired (S_FALSE) still reads, as the game");
    }
    {
        auto device = MakeDevice();
        device.read = kBufferOverflow;
        device.records = 10;
        Buffer buffer;
        std::uint32_t count = 10;
        const auto r = kbcf::Fetch(&device, &count, buffer.records);
        Expect(r.outcome == kbcf::Outcome::kRead && count == 10, "a full buffer that overflowed (a success code) keeps all 10");
    }
    {
        auto device = MakeDevice();
        device.records = 4;
        device.firstKey = 0xFE;  // 0xFE, 0xFF fit; 0x100, 0x101 don't
        Buffer buffer;
        std::uint32_t count = 10;
        const auto r = kbcf::Fetch(&device, &count, buffer.records);
        Expect(count == 2 && r.dropped == 2, "records with a key code above 0xFF are dropped");
        Expect(buffer.records[0].offset == 0xFE && buffer.records[1].offset == 0xFF, "the kept records stay in order");
    }
    {
        auto device = MakeDevice();
        const auto r = kbcf::Fetch(&device, nullptr, nullptr);
        Expect(r.asked == 0 && device.acquires == 0, "no count pointer: nothing is read");
    }
    {
        // The fingerprint table (GameFingerprints.h): exactly the five builds, each with its own IDs.
        namespace code = kbcf::code;
        Expect(std::size(code::kBuilds) == 5, "the table has exactly five builds");
        const auto* se = code::FindBuild(1, 5, 97);
        const auto* ae1170 = code::FindBuild(1, 6, 1170);
        const auto* gog = code::FindBuild(1, 6, 1179);
        const auto* gog659 = code::FindBuild(1, 6, 659);
        const auto* ae17 = code::FindBuild(1, 7, 104);
        Expect(se && ae1170 && gog && ae17, "SE 1.5.97, AE 1.6.1170, GOG AE 1.6.1179 and AE 1.7.104 each have a row");
        Expect(!code::FindBuild(1, 5, 80) && !code::FindBuild(1, 6, 640) && !code::FindBuild(1, 6, 629) && !code::FindBuild(1, 6, 1130) && !code::FindBuild(1, 4, 15),
               "SE 1.5.80, AE 1.6.640, AE 1.6.629, AE 1.6.1130 and VR 1.4.15 have none");
        if (gog) {
            Expect(gog->fetchId == 68678 && gog->processId == 68782, "GOG 1.6.1179 keeps AE IDs 68678 and 68782");
            Expect(gog->fetch.size == 0x7E && gog->fetch.hash == 0x1ED33437ACCB6088, "GOG 1.6.1179's read: 0x7E bytes, hash 1ED33437ACCB6088 (AE's)");
            Expect(gog->processStart.size == 0xA6 && gog->processStart.hash == 0x38A7841C1803B3C1 && gog->processCallFetch == 0xA1,
                   "GOG 1.6.1179's caller: 0xA6 bytes, hash 38A7841C1803B3C1, the call at +0xA1");
            Expect(std::string_view(gog->name) == "AE 1.6.1179", "GOG 1.6.1179's row is named AE 1.6.1179 in the log");
            // What SKSEPlugin_Version declares for it: REL::Version's packing, major << 24 | minor << 16 | patch << 4 | last.
            const auto packed = std::uint32_t{ gog->major } << 24 | std::uint32_t{ gog->minor } << 16 | std::uint32_t{ gog->patch } << 4 | gog->type;
            Expect(gog->type == code::kGOG && packed == 0x010649B1, "GOG 1.6.1179 is declared as 1.6.1179.1 (010649B1), the value GOG's SKSE compares");
        }
        Expect(gog659 != nullptr, "GOG AE 1.6.659 has a row");
        if (gog659) {
            Expect(gog659->fetchId == 68678 && gog659->processId == 68782, "GOG 1.6.659 keeps AE IDs 68678 and 68782");
            Expect(gog659->fetch.size == 0x7E && gog659->fetch.hash == 0x1ED33437ACCB6088, "GOG 1.6.659's read: 0x7E bytes, hash 1ED33437ACCB6088 (AE's)");
            Expect(gog659->processStart.size == 0xA6 && gog659->processStart.hash == 0xB448FFA49C4677CE && gog659->processCallFetch == 0xA1,
                   "GOG 1.6.659's caller: 0xA6 bytes, hash B448FFA49C4677CE, the call at +0xA1");
            Expect(std::string_view(gog659->name) == "AE 1.6.659", "GOG 1.6.659's row is named AE 1.6.659 in the log");
            const auto packed = std::uint32_t{ gog659->major } << 24 | std::uint32_t{ gog659->minor } << 16 | std::uint32_t{ gog659->patch } << 4 | gog659->type;
            Expect(gog659->type == code::kGOG && packed == 0x01062931, "GOG 1.6.659 is declared as 1.6.659.1 (01062931)");
            Expect(code::FindRuntime(1, 6, 659, code::kGOG) == gog659 && !code::FindRuntime(1, 6, 659, code::kSteam),
                   "SKSE's 1.6.659.1 finds the GOG 1.6.659 row; 1.6.659.0 doesn't");
            Expect(gog && gog659->processStart.hash != gog->processStart.hash, "GOG 1.6.659's caller hashes differently from 1.6.1179's");
        }
        bool steamRows = true;
        for (const auto& build : code::kBuilds) {
            steamRows = steamRows && (&build == gog || &build == gog659 || build.type == code::kSteam);
        }
        Expect(steamRows, "every other row is a Steam build (runtime type 0), declared as before");
        Expect(code::FindRuntime(1, 6, 1179, code::kGOG) == gog && !code::FindRuntime(1, 6, 1179, code::kSteam),
               "SKSE's 1.6.1179.1 finds the GOG row; 1.6.1179.0 doesn't");
        Expect(code::FindRuntime(1, 6, 1170, code::kSteam) == ae1170 && !code::FindRuntime(1, 6, 1170, code::kGOG) &&
                   code::FindRuntime(1, 7, 104, code::kSteam) == ae17 && code::FindRuntime(1, 5, 97, code::kSteam) == se &&
                   !code::FindRuntime(1, 6, 1170, 2),
               "the Steam builds are found as x.y.z.0 only, as in 1.2.1");
        if (se && ae1170 && gog && ae17) {
            Expect(gog->processStart.hash != ae1170->processStart.hash && gog->processStart.hash != ae17->processStart.hash &&
                       gog->processStart.hash != se->processStart.hash,
                   "GOG's caller hashes differently from every other build's");
            Expect(se->fetchId == 67376 && se->processId == 67472, "SE 1.5.97 uses SE IDs 67376 (the read) and 67472 (its caller)");
            Expect(se->fetch.size == 0x7E && se->fetch.hash == 0x1ED33437ACCB6088, "SE 1.5.97's read: 0x7E bytes, hash 1ED33437ACCB6088");
            Expect(se->processStart.size == 0xA6 && se->processStart.hash == 0xD6A04AFD83048273 && se->processCallFetch == 0xA1,
                   "SE 1.5.97's caller: 0xA6 bytes, hash D6A04AFD83048273, the call at +0xA1");
            Expect(se->fetch.hash == ae1170->fetch.hash && se->fetch.size == ae1170->fetch.size, "SE's read is AE's, byte for byte (same hash)");
            Expect(se->processStart.hash != ae1170->processStart.hash && se->processStart.hash != ae17->processStart.hash,
                   "SE's caller hashes differently from both AE callers");
            Expect(ae1170->fetchId == 68678 && ae1170->processId == 68782 && ae17->fetchId == 68678 && ae17->processId == 68782,
                   "both AE builds keep AE IDs 68678 and 68782");
            Expect(ae1170->fetch.size == 0x7E && ae1170->fetch.hash == 0x1ED33437ACCB6088 && ae1170->processStart.size == 0xA6 &&
                       ae1170->processStart.hash == 0x7D6240A7C28017B2 && ae1170->processCallFetch == 0xA1,
                   "AE 1.6.1170's row is unchanged from 1.1.1");
            Expect(ae17->fetch.size == 0x7E && ae17->fetch.hash == 0x1ED33437ACCB6088 && ae17->processStart.size == 0xA6 &&
                       ae17->processStart.hash == 0x3BA2D36D1EEECF54 && ae17->processCallFetch == 0xA1,
                   "AE 1.7.104's row is unchanged from 1.1.1");
        }
        bool callsLast = true;
        for (const auto& build : code::kBuilds) {
            callsLast = callsLast && build.processCallFetch + 5 == build.processStart.size;
        }
        Expect(callsLast, "every row's caller range ends with its 5-byte call to the read");
    }
    {
        const std::uint8_t bytes[] = { 'a', 'b', 'c' };
        Expect(kbcf::code::Fnv1a64(bytes, 3) == 0xE71FA2190541574B, "FNV-1a 64 of \"abc\"");
        Expect(kbcf::code::kBufferOffset + kbcf::code::kBufferRecords * sizeof(kbcf::Record) == 0x168,
               "ten records end where the key tables start (+0x168)");
    }

    std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "all passed", g_failures);
    return g_failures ? 1 : 0;
}
