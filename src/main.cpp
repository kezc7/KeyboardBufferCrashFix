// Keyboard Buffer Crash Fix (Skyrim AE 1.6.1170 and 1.7.104, SKSE).
//
// A vanilla crash, traced in the author's game on 2026-12-15 (the crash log,
// then the code read from the running game):
//
//   Clicking back into the game, Alt-Tab Stuck Key Fix resets the keyboard
//   and runs one keyboard update, BSWin32KeyboardDevice::Process (ID 68782),
//   while Windows is still activating the window. Process sets its record
//   count to 10, asks DirectInput for the keys pressed since the last frame
//   (ID 68678), and doesn't check whether DirectInput answered. At that moment
//   it hadn't: the count stayed 10, and Process read ten records it wasn't
//   given. The third was never written, and its "key code", 0xF0ED4CBE, was
//   used as an index into a 256-byte key table: an access violation at
//   SkyrimSE+0xCDE0A2.
//
// The fix: ID 68678 is replaced by the same read, done the same way (Acquire,
// Poll, GetDeviceData), except that when there is no device or the read
// fails, the count is set to 0 -- no keys this update -- and records whose key
// code doesn't fit the key tables are dropped. The next frame's update reads
// the keys as usual. Nothing else in the game is changed. GameFingerprints.h
// has the evidence, one row per build of the game; KeyboardFetch.h has the read.

#include "pch.h"

#include <atomic>
#include <cstring>
#include <format>
#include <string>

#include "GameFingerprints.h"
#include "KeyboardFetch.h"

namespace
{
    constexpr std::string_view kName = "KeyboardBufferCrashFix";
    constexpr REL::Version kVersion{ KBCF_VERSION_MAJOR, KBCF_VERSION_MINOR, KBCF_VERSION_PATCH, 0 };
    constexpr REL::Version kAE1170{ 1, 6, 1170, 0 };
    constexpr REL::Version kAE17{ 1, 7, 104, 0 };  // not in CommonLib's SKSE/Version.h

    // The fingerprints for the running build, or null if it isn't one this plugin knows.
    const kbcf::code::Build* FindBuild(const REL::Version& a_runtime)
    {
        for (const auto& build : kbcf::code::kBuilds) {
            if (a_runtime == REL::Version{ build.major, build.minor, build.patch, 0 }) {
                return &build;
            }
        }
        return nullptr;
    }

    std::atomic<std::uint32_t> g_saves{ 0 };
    std::atomic<std::uint32_t> g_dropped{ 0 };

    // The first few of each, then every 100th, so a bad case can't flood the log.
    bool ShouldLog(std::uint32_t a_count)
    {
        return a_count <= 20 || a_count % 100 == 0;
    }

    // In place of ID 68678: (unused, IDirectInputDevice8*, &count, records).
    void Fetch(void*, void* a_device, std::uint32_t* a_count, kbcf::Record* a_buffer)
    {
        const auto result = kbcf::Fetch(a_device, a_count, a_buffer);
        if (result.outcome == kbcf::Outcome::kReadFailed || (result.outcome == kbcf::Outcome::kNoDevice && result.asked != 0)) {
            const auto count = ++g_saves;
            if (ShouldLog(count)) {
                if (result.outcome == kbcf::Outcome::kReadFailed) {
                    SKSE::log::warn("the keyboard read failed (DirectInput {:08X}); used no keys this update instead of {} "
                                    "records it didn't fill (#{})",
                                    static_cast<std::uint32_t>(result.hr), result.asked, count);
                } else {
                    SKSE::log::warn("the keyboard had no DirectInput device; used no keys this update instead of {} "
                                    "records it didn't fill (#{})",
                                    result.asked, count);
                }
            }
        }
        if (result.dropped != 0) {
            const auto count = g_dropped += result.dropped;
            if (ShouldLog(count)) {
                SKSE::log::warn("dropped {} keyboard record(s) with a key code above 0xFF ({} so far)", result.dropped, count);
            }
        }
    }

    bool CallsTo(std::uintptr_t a_site, std::uintptr_t a_target)
    {
        if (*reinterpret_cast<const std::uint8_t*>(a_site) != 0xE8) {
            return false;
        }
        std::int32_t rel = 0;
        std::memcpy(&rel, reinterpret_cast<const void*>(a_site + 1), sizeof(rel));
        return a_site + 5 + rel == a_target;
    }

    std::string Hex(std::uintptr_t a_address, std::size_t a_size)
    {
        std::string text;
        for (std::size_t i = 0; i < a_size; ++i) {
            text += std::format("{:02X}", *reinterpret_cast<const std::uint8_t*>(a_address + i));
        }
        return text;
    }

    void Install(const kbcf::code::Build& a_build, const std::string& a_runtime)
    {
        const auto base = REL::Module::get().base();
        const auto fetch = REL::Relocation<std::uintptr_t>{ REL::ID(kbcf::code::kFetchId) }.address();
        const auto process = REL::Relocation<std::uintptr_t>{ REL::ID(kbcf::code::kProcessId) }.address();

        struct Check
        {
            const char*                      what;
            bool                             ok;
            std::uintptr_t                   address;
            const kbcf::code::Fingerprint*   fingerprint;  // null for a call site
        };
        const Check checks[] = {
            { "keyboard read (ID 68678)", kbcf::code::Matches(fetch, a_build.fetch), fetch, &a_build.fetch },
            { "keyboard update (ID 68782)", kbcf::code::Matches(process, a_build.processStart), process, &a_build.processStart },
            { "keyboard update's call to the read", CallsTo(process + a_build.processCallFetch, fetch), process + a_build.processCallFetch, nullptr },
        };
        bool ok = true;
        for (const auto& check : checks) {
            if (check.ok) {
                continue;
            }
            ok = false;
            SKSE::log::error("the game's {} isn't the original AE {} code: another mod has changed it", check.what, a_runtime);
            if (check.fingerprint) {
                const auto size = check.fingerprint->size;
                SKSE::log::error("    found {:X} bytes at SkyrimSE+{:X} hashing to {:016X} (expected {:016X}): {}", size,
                                 check.address - base, kbcf::code::Fnv1a64(reinterpret_cast<const std::uint8_t*>(check.address), size),
                                 check.fingerprint->hash, Hex(check.address, size));
            } else {
                SKSE::log::error("    found {} at SkyrimSE+{:X}", Hex(check.address, 5), check.address - base);
            }
        }
        if (!ok) {
            SKSE::log::error("not installed: this fix is inactive, and the game has been left unchanged");
            return;
        }

        SKSE::AllocTrampoline(14);
        SKSE::GetTrampoline().write_branch<5>(fetch, &Fetch);
        SKSE::log::info("installed at SkyrimSE+{:X} (ID {}): a failed keyboard read now gives no keys instead of old records",
                        fetch - base, kbcf::code::kFetchId);
    }

    void InitialiseLog()
    {
        const auto directory = SKSE::log::log_directory();
        if (!directory) {
            return;
        }
        const auto path = *directory / std::format("{}.log", kName);
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
        auto log = std::make_shared<spdlog::logger>("global", std::move(sink));
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(log));
        spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
    }

    constexpr SKSE::PluginDeclaration MakePluginDeclaration()
    {
        return SKSE::PluginDeclaration({
            SKSE::PluginDeclaration::VersionNumber(kVersion),
            SKSE::PluginDeclaration::String<256>(kName),
            SKSE::PluginDeclaration::String<256>("KezC7"),
            SKSE::PluginDeclaration::String<252>(),
            SKSE::StructCompatibility::Independent,
            SKSE::PluginDeclaration::RuntimeCompatibility(kAE1170, kAE17),
            SKSE::PluginDeclaration::VersionNumber(0)
        });
    }
}

extern "C" [[maybe_unused]] __declspec(dllexport) constinit SKSE::PluginDeclaration SKSEPlugin_Version = MakePluginDeclaration();

// Only the SE and VR loaders call this; it declines everything but AE 1.6.1170 and 1.7.104.
extern "C" __declspec(dllexport) bool SKSEAPI SKSEPlugin_Query(const SKSE::QueryInterface* a_skse, SKSE::PluginInfo* a_info)
{
    if (!a_skse || !a_info || a_skse->IsEditor()) {
        return false;
    }
    a_info->infoVersion = SKSE::PluginInfo::kVersion;
    a_info->name = kName.data();
    a_info->version = kVersion.pack();
    return FindBuild(a_skse->RuntimeVersion()) != nullptr;
}

extern "C" __declspec(dllexport) bool SKSEAPI SKSEPlugin_Load(const SKSE::LoadInterface* a_skse)
{
    const auto* build = a_skse ? FindBuild(a_skse->RuntimeVersion()) : nullptr;
    if (!build || a_skse->IsEditor()) {
        return false;
    }
    SKSE::Init(a_skse);
    InitialiseLog();
    const auto runtime = a_skse->RuntimeVersion().string(".");
    SKSE::log::info("{} {} on Skyrim {}", kName, kVersion.string("."), runtime);
    Install(*build, runtime);
    return true;
}
