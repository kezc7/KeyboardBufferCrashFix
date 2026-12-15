// The keyboard read (src/KeyboardFetch.h) against a fake DirectInput device,
// and the fingerprint hash against known values. No game needed:
//   xmake build fetchtest  then  xmake run fetchtest

#include <cstdio>
#include <cstring>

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
        const std::uint8_t bytes[] = { 'a', 'b', 'c' };
        Expect(kbcf::code::Fnv1a64(bytes, 3) == 0xE71FA2190541574B, "FNV-1a 64 of \"abc\"");
        Expect(kbcf::code::kBufferOffset + kbcf::code::kBufferRecords * sizeof(kbcf::Record) == 0x168,
               "ten records end where the key tables start (+0x168)");
    }

    std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "all passed", g_failures);
    return g_failures ? 1 : 0;
}
