set_xmakever('3.0.1')

set_project('KeyboardBufferCrashFix')
local release_version = '1.2.3'
local release_major, release_minor, release_patch = release_version:match('^(%d+)%.(%d+)%.(%d+)$')
set_version(release_version)
set_license('GPL-3.0-or-later')

set_languages('c++23')
set_encodings('utf-8')
set_warnings('allextra')
set_policy('package.requires_lock', true)
set_toolset('msvc', 'ninja')

add_rules('mode.debug', 'mode.releasedbg', 'mode.release')

-- lib/commonlibsse-ng is not tracked (see README: Building). Without it only fetchtest is available.
local commonlib = path.join(os.projectdir(), 'lib', 'commonlibsse-ng')
local have_commonlib = os.isdir(commonlib)
if have_commonlib then
    includes(commonlib)
end

-- The keyboard read against a fake device, and the fingerprint hash. No game needed:
--   xmake build fetchtest  then  xmake run fetchtest
target('fetchtest')
    set_kind('binary')
    set_default(false)
    set_arch('x64')
    add_files('tests/fetchtest.cpp')
    add_includedirs('src')
    add_defines('NOMINMAX', 'WIN32_LEAN_AND_MEAN')

if have_commonlib then
    -- Skyrim SE 1.5.97, AE 1.6.1170, GOG AE 1.6.659 (experimental), GOG AE 1.6.1179 and AE 1.7.104, one DLL (SE and AE IDs). Configure with:
    --   xmake f -y -p windows -a x64 -m release --vs=2022 --skyrim_se=y --skyrim_ae=y --skyrim_vr=n
    target('KeyboardBufferCrashFix')
        add_deps('commonlibsse-ng')
        add_rules('commonlib.plugin')
        if has_config('skyrim_ae') and not has_config('skyrim_se') and not has_config('skyrim_vr') then
            add_defines('SKYRIM_SUPPORT_AE=1')
        end
        set_symbols('debug', 'embed')
        add_shflags('/PDBALTPATH:%_PDB%', '/OPT:REF', '/OPT:ICF', '/INCREMENTAL:NO', { tools = 'link', force = true })
        add_defines('KBCF_VERSION_MAJOR=' .. release_major,
                    'KBCF_VERSION_MINOR=' .. release_minor,
                    'KBCF_VERSION_PATCH=' .. release_patch,
                    'NOMINMAX', 'WIN32_LEAN_AND_MEAN')
        on_load(function(target)
            target:data_set('commonlib.plugin.config', {
                name = 'KeyboardBufferCrashFix',
                author = 'KezC7',
                description = "Stops the keyboard update reading key records DirectInput didn't give it (vanilla crash on refocus)."
            })
        end)
        add_files('src/**.cpp')
        add_includedirs('src')
        set_pcxxheader('src/pch.h')
end
