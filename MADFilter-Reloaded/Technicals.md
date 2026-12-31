# MADFilter Reloaded technical reference

Updated 2026-12-31. This is the developer reference. For installation and game
testing, start with [HOW_TO_USE.md](HOW_TO_USE.md).

## Reading order

1. [Current release and evidence](#current-candidate)
2. [Build from source](#build-from-source)
3. [Decoder contract](#decoder-contract)
4. [Host policy](#host-policy)
5. [Registration and diagnostics](#registration-and-diagnostics)
6. [Security and validation](#security-and-validation)

For a side-by-side overview, see the [decoder comparison matrix](#decoder-comparison-matrix).

<a id="current-candidate"></a>
## Current release

Release: **2.1.1**, tag `v2.1.1`; binary version `2.1.1.0`. There is one distributable x86 build targeting Windows XP through Windows 11,
using `v141_xp` and a static CRT. No separate modern release is produced.
Platform targeting is distinct from runtime qualification.

| Artifact | SHA-256 |
|---|---|
| Current 2.1.1 filter (`MADFilterReloaded.ax`) | `25207EC0015C9373F07BB6A095EE17581D05A14D86908BA7B0616F0FD1FA7915` |
| Current 2.1.1 helper (`MADFilterRegister.exe`) | `D62A561C831B6AA5A0E147CFE58F1BA07D82F4073C5F878FF7D9FA33358374BC` |
| Previous 2.1.0 filter | `C7107489B42BBAE1127D8BD4996946E555B241ABFC33FBE6EF825BFDC1399E51` |
| Previous 2.1.0 helper | `63EF5E3AECA3B6B13573DD7595379A15A05DF0C695A0A3E7EFF028857BA01A9D` |

Release 2.1.1 retains all five 2.1.0 fixes and adds fixes for 12 additional
post-2.1.0 audit findings:

1. Sync acquisition prevents shorter tentative false-positive headers inside an
   opening frame payload from discarding frame 0 across chunk boundaries, and
   prefers confirmed two-frame sync over earlier tentative matches.
2. `mad_fixed_to_s16` clips before rounding (preventing signed 32-bit overflow
   and sign-inverted clipping) and `maddec_soft_reset` clears stale Layer III
   bit-reservoir metadata (`stream.md_len`, `freerate`, `skiplen`).
3. `Receive()` allows up to 32 bounded 64-frame carry drains per call (preventing
   `VFW_E_BUFFER_OVERFLOW` on valid low-bitrate or large-chunk streams),
   propagates downstream `S_FALSE` in `Receive()` and `EndOfStream()`, and
   propagates `m_discontinuity_pending` onto extra outputs.
4. `DiagRing` uses a leaf `CRITICAL_SECTION`, removing the async `BeginFlush()`
   data race; `Stop()`, generic `EndFlush()`, and seek-to-EOF `EndOfStream()`
   discard stale buffered data instead of leaking pre-stop/pre-seek audio.
5. `ResetDiagnosticBaseline()` syncs to cumulative decoder totals; host
   detection uses locale-independent ASCII matching (`Oblivion.exe` on Turkish
   locales); `DecideBufferSize()` preserves larger downstream allocator
   properties; `BreakConnect()` clears stale connection formats.
6. `MADFilterRegister.exe` hardens registry reads, checks WOW64 64-bit hive
   fallback accurately, displays `File:` and `Merit:` in `/status`, supports
   forward-slash/relative paths and `Ctrl+C` cleanup in `/launch`, prints
   wide paths safely, accepts case-insensitive switches, and updates its
   missing-DLL `/unregister` message and `v2.1.1` banner.
7. `BoundedBuffer` fixes null-allocation `free_space()` and post-write guard
   zeroing; `madfuzz` handles expected format-change rejections and EOF drain;
   `maddec_test` uses dynamic PCM sizing, EOF draining, and bounds checks;
   `libmad/include/mad.h.in` uses `@PROJECT_VERSION_*@` (`0.16.4`).

| Check | Evidence and scope |
|---|---|
| Single 2.1.1 release build, 2026-12-30 | Fresh `v141_xp` Release, static CRT; CTest 4/4 on Windows 11 (`boundary_test` 64/64) |
| Current 2.1.1 binary inspection | Both x86 (`0x014c`), OS/subsystem 5.1; imports limited to `ADVAPI32.dll`, `KERNEL32.dll`, `ole32.dll`, `SHELL32.dll` |
| Current 2.1.1 generated rate/channel fixtures | 18 fixtures, 198 offset/chunk cases passed |
| Current 2.1.1 fuzz & CLI checks | 200 generated corpus cases + midstream format-change fixture passed; 16 batch checks passed |
| Clean 2.1.1 source-archive rebuild | Extracted source + dependency ZIPs rebuilt with `v141_xp`/static CRT; CTest 4/4 passed |
| 2.1.1 Steam Fallout 3 GOTY play session, 2026-12-31 | ~10m39s elapsed (`1.7.0.4`, AppID `22370`), positive feedback, zero crash events, dual-view cleanup passed (64-bit PS monitor saw only 7 WOW64 host modules) |
| 2.1.1 Steam Fallout 3 GOTY 32-bit WOW64 check, 2026-12-31 | ~45s elapsed (`SysWOW64` 32-bit PS); exact `MADFilterReloaded.ax` SHA-256 loaded in-process (108 modules observed), exit `0`, zero crash events, dual-view cleanup passed |
| Prior 2.1.0 Fallout 3 & New Vegas sessions (2026-10-26) | Fallout 3 (~54m26s) and New Vegas retry (~11m39s) passed on Windows 11 with observed filter loading; **not yet re-run on 2.1.1 for New Vegas** |

The 2026-12-31 Fallout 3 GOTY `1.7.0.4` checks used the packaged 2.1.1
filter/helper through `Run-Game.bat` with file diagnostic logging off and
temporary `SteamAppId`/`SteamGameId=22370`. The ~10m39s play session received
positive overall feedback (`479.4` CPU s, `619.8 MB` WS, `Responding: true`),
zero matching Application crash events (`1000`/`1001`), and verified dual-view
cleanup (`/status`: `NOT REGISTERED`). Because that monitor ran in 64-bit
PowerShell 5.1 (enumerating only 7 WOW64 host modules and returning `null` for
`Start-Process.ExitCode` despite `Unregistration complete.` in
`launch.out.log`), a follow-up 32-bit `SysWOW64` PowerShell run (~45s,
`PID 45500`) verified in-process `MADFilterReloaded.ax` loading (`25207EC0…`,
108 modules observed; `mp3dmod.dll` also observed), launcher exit `0`, zero
crash events, and independent dual-view cleanup. Module observation does not
inspect DirectShow graph topology or per-stream PCM delivery. The earlier 2.1.0
game sessions used the previous filter/helper with confirmed filter module
loading; an initial 2.1.0 New Vegas startup failed before the filter loaded
and its unchanged retry passed. Fresh 2.1.1 New Vegas and Oblivion sessions,
other PCs, longer sessions, all gameplay scenarios, and legacy Windows
(XP/Vista/7/8/10) remain unqualified. PE/import checks do not establish
XP/Vista/7/8/10 runtime compatibility.

<a id="build-from-source"></a>
## Build from source

1. Download the project source ZIP and the matching
   `MADFilter-Reloaded-2.1.1-dependency-source.zip` from the same release.
   Extract the project ZIP first, then extract the dependency ZIP into the
   resulting project root so `MADFilter-Reloaded/` and `libmad/` are siblings.
   For a Git clone, extract the dependency ZIP into the repository root.
   Use this exact dependency snapshot rather than the latest upstream branch.
   Install Visual Studio with the v141_xp C++ toolset,
   its XP SDK support, CMake 3.16+, and DirectShow base-class headers plus an
   x86 `strmbase.lib` rebuilt with v141_xp and the static CRT.
2. Open PowerShell in `MADFilter-Reloaded/`. Substitute your actual SDK paths
   for the two example `C:/SDK` paths below.
3. Configure, build, then run the tests:

```powershell
cmake -G "Visual Studio 17 2022" -A Win32 -T v141_xp -S . -B build-release `
  -DTARGET_WINDOWS_XP=ON `
  -DDIRECTSHOW_INCLUDE_DIR="C:/SDK/baseclasses" `
  -DSTRMBASE_LIB="C:/SDK/lib/x86/strmbase.lib"
cmake --build build-release --config Release
ctest --test-dir build-release -C Release --output-on-failure
```

4. Check `build-release/src/filter/Release/MADFilterReloaded.ax` and
   `build-release/Release/MADFilterRegister.exe`. The single release uses the static CRT.
5. Keep these artifacts distinct from any previously game-tested binary until
   their identity and required tests have been checked.

Release configuration rejects non-v141_xp MSVC filter builds and disabling
TARGET_WINDOWS_XP. Internal ENABLE_ASAN diagnostics may use a modern compiler
with TARGET_WINDOWS_XP=OFF; they are never release assets. The packaging gate
checks the canonical build-release toolset, binary identities, x86 machine type,
PE 5.1 versions, and absence of modern VC runtime DLL imports.

Windows XP use requires an Administrator account or XP Run as with administrator
credentials. PowerShell examples are development/newer-Windows conveniences;
the packaged batch scripts and native helper do not require PowerShell.

<a id="decoder-contract"></a>
## Decoder contract

The x86 DirectShow transform owns a separate libmad decoder per instance and
statically links Tenacity libmad 0.16.4. Input is MPEG-1/2/2.5 Layers I, II, III;
output is signed 16-bit PCM, mono/stereo, at the source rate. Supported MPEG
rates are 48, 44.1, 32, 24, 22.05, 16, 12, 11.025, and 8 kHz.

| Limit | Value |
|---|---|
| Decoder input | 8 KiB plus libmad guard bytes |
| Compressed carry | 256 KiB per filter instance |
| Work per transform / extra output | 64 decoded/discarded frames (up to 32 extra carry outputs per `Receive`) |
| Output allocation | Clamped to 192-256 KiB |
| Consecutive errors | 128 |
| Sync search | 512 KiB |
| Preroll search cap | 32 frames |
| Consecutive concealment | 8 frames |

Recoverable parsed audio-frame errors receive replacement duration per damaged
frame. Header/sync loss without a trustworthy frame retains one replacement
per error burst. This preserves the tested timeline; it cannot recover missing
audio or establish the cause of every live cutoff. Bounds constrain resource
use but do not prove that every path is safe or terminating.

<a id="host-policy"></a>
## Host policy

Construction uses `GetModuleFileNameW(nullptr, ...)` and a case-insensitive
basename match for `Fallout3.exe`, `FalloutNV.exe`, or `Oblivion.exe`.
There is no archive inspection, upstream graph walk, or game-version validation.

| Policy | Generic host | Recognized Bethesda host |
|---|---|---|
| Output timestamps | Segment-relative | Suppressed |
| New segment | Reset decoder and carry | Retain state for monotonic delta 0-600 seconds |
| Input discontinuity | Reset | Ignore per-sample flags |
| Initial audio preroll | Existing threshold outputs fifth frame, withholding four | Zero; recovery may adapt |
| Backward jump or Stop | Reset | Backward jump resets; Stop forces reset on next segment |

Metadata-frame discard is separate from audio preroll. Historical descriptions
of "5-frame preroll" refer to the threshold; they do not mean five audio frames
are actually withheld by the current ordinary path.

`MADFILTER_BSAUDIO=1` forces the full policy for an unrecognized host.
`MADFILTER_NO_TIMESTAMPS=1` suppresses timestamps only. These are diagnostic
overrides. Any nonempty value enables the respective flag, including `0`;
remove the environment variable to stop forcing it.

The filter accepts MPEG media types, not Ogg decoding. Do not generalize the
inspected game assets into a claim about every possible NPC audio source.
The filter contains no NPC-conversation or radio-volume control. Reported
Fallout 3 muting and New Vegas volume reduction during dialogue are observations;
their precise engine implementation was not established by these tests.

<a id="registration-and-diagnostics"></a>
## Registration and diagnostics

| Helper command | Effect |
|---|---|
| `/status` | Read-only class and DirectShow registration report (name, CLSID, file path, merit); no elevation required |
| `/register` | System-wide 32-bit registration at normal merit |
| `/fallout3` | System-wide 32-bit registration at preferred merit |
| `/launch <exe> [args...]` | Preferred registration, CreateProcessW, wait, exit-code retrieval, unregister |
| `/unregister` | Remove registration |

Mutating commands require Administrator rights. `/launch` returns the game exit
code when cleanup succeeds; cleanup failure makes the helper fail. Registration
is not process-isolated. A launcher that exits before its child ends the helper's
registration lifetime too soon. Forced termination or power loss requires
manual cleanup. `/status` is not the independent multi-key/dual-view cleanup
audit used in the recorded game validation.

Steam New Vegas direct launch was tested with Steam running and process-local
`SteamAppId=22380` and `SteamGameId=22380`. The user guide shows a temporary
PowerShell setup that restores prior values. This does not qualify arbitrary
mod-loader launch chains.

For a deliberate short diagnostic capture, in the same PowerShell window used
to launch the game:

```powershell
$env:MADFILTER_DIAG_LOG = "$env:TEMP\madfilter.log"
# Run the helper and let the game exit before removing the variable.
Remove-Item Env:MADFILTER_DIAG_LOG
```

Snapshots are written synchronously during Stop, EOF, and destruction. File
logging is off by default because disabling it improved reported lag/cutoffs.
Inspect logs for paths before sharing. `policy a=0 b=1` and `source-bsa` identify
the special policy; `source-generic` identifies the ordinary policy.

Release 2.1.1 includes the same four batch entry points:

| Script | Helper call |
|---|---|
| `Register.bat` | `/fallout3` (preferred merit) |
| `Unregister.bat` | `/unregister` |
| `Status.bat` | `/status` |
| `Run-Game.bat` | `/launch <exe>` (preferred merit, wait, unregister) |

The Install/Uninstall aliases were removed in 2.1.0-rc.2. The four batch
scripts retain identical contents to 2.1.0; only the native helper and filter
changed in 2.1.1. Users choose Run as administrator for mutating operations.
The scripts do not self-elevate. Earlier release-candidate archives remain unchanged.

Scripts disable delayed expansion, quote paths, use `shift /1` to preserve the
script path when consuming `/nopause`, initialize failure status, and propagate
helper exit codes. Run-Game accepts one executable path, prompted if absent,
and optional `/nopause` before or after it. Additional game arguments require
the native helper. Start unregistered: cleanup removes registration and does
not restore a pre-existing installation. Steam setup and mod-loader lifetimes
are not handled by the generic script.

`python tests/integration/test_batch_helpers.py` passes 16 isolated Windows
cases using a compiled stand-in helper. It also checks
the exact four-script inventory. Cases cover modes, failures, missing files, quoted
prompted paths, argument order, and special-character paths. No registration,
interactive elevation, or live game run is performed by those checks.

### Modding tools and GECK

These are source-based compatibility expectations, not runtime qualification.
MADFilter is an x86 DirectShow COM filter, not an ESP/ESM or script-extender
plugin. Registration is system-wide and persists across mod-manager profiles.
A 64-bit tool cannot load this x86 filter itself, but can launch a 32-bit game
that uses it. Selection still depends on the application's audio graph.

| Workflow | Expected behavior and limits |
|---|---|
| Mod Organizer 2 | Register separately, then launch through MO2 to retain its virtual file system. Do not replace that launch with a direct Run-Game invocation. |
| Vortex or FOMM | Register separately and retain the existing game/script-extender launch entry. MADFilter needs no deployment into Data and has no plugin load-order position. |
| FOSE or xNVSE | The eventual game process determines the automatic policy. Standard Fallout3.exe/FalloutNV.exe names remain recognized regardless of the loader. |
| 4GB-patched games or TTW | If the running executable retains a recognized name, the same host policy applies. This is not a compatibility test of the patch or mod list. |
| GECK / GECK Extender | GECK.exe is not on the automatic Bethesda-policy list. A compatible MPEG DirectShow preview may select MADFilter with generic settings; its actual playback path and filter selection require a separate trace. |
| Audio previews in other tools | A preview is affected only if it uses a compatible 32-bit DirectShow MPEG graph and selects MADFilter. Ogg decoding and audio editing/encoding are outside this filter's scope. |

The launch helper uses CreateProcessW and waits on that process handle only;
it does not track descendant processes. An early-exiting loader can therefore
trigger unregistration while the game is still running. Persistent registration
avoids this lifetime dependency. It does not require elevating the mod manager.
Do not force MADFILTER_BSAUDIO for GECK as a default workaround: the editor's
seek/timestamp requirements have not been qualified against that policy.

MO2 documents its launch/VFS requirement in the
[Executables window guide](https://github.com/ModOrganizer2/modorganizer/wiki/Executables-window).
[FOSE](https://fose.silverlock.org/) describes its scripting extension role;
[xNVSE's author documentation](https://www.nexusmods.com/newvegas/mods/67883?tab=docs)
describes the editor launch option and GECK Extender alternative. These sources
describe the tools, not a certification of MADFilter integration.

### Advanced registration and policy overrides

For normal-priority registration, from an Administrator PowerShell window in
the package folder:

```powershell
.\MADFilterRegister.exe /register
```

For a deliberate forced Bethesda-policy test with an unrecognized host:

```powershell
$previousPolicy = $env:MADFILTER_BSAUDIO
try {
    $env:MADFILTER_BSAUDIO = '1'
    .\MADFilterRegister.exe /launch "C:\Games\Example\Game.exe"
} finally {
    $env:MADFILTER_BSAUDIO = $previousPolicy
}
```

Recognized Fallout 3, New Vegas, and Oblivion executables need no override.
Unregister with `.\MADFilterRegister.exe /unregister` after a persistent
installation or an interrupted session.

<a id="decoder-comparison-matrix"></a>
### MADFilter vs MADFilter Reloaded vs Windows decoder

The Windows column refers specifically to the **Windows Media MP3 Decoder**
(`mp3dmod.dll`, `CLSID_CMP3DecMediaObject`) used as a DMO through DirectShow's
DMO Wrapper. Windows also has other MPEG audio components; this column does
not describe every installed decoder or guarantee which one a game selects.
Microsoft documents this decoder's formats and DMO/MFT interfaces in its
[MP3 decoder reference](https://learn.microsoft.com/en-us/windows/win32/medfound/windows-media-mp3-decoder)
and the DirectShow integration in its
[DMO Wrapper reference](https://learn.microsoft.com/en-us/windows/win32/directshow/dmo-wrapper-filter).

The original column describes the inspected 1.0.0.3 source and package readme.
Its preserved libmad header identifies version 0.15.0 (beta); the original
distributed binary has not been rebuilt or requalified for this comparison.
"Not evaluated" identifies an evidence limit, rather than a missing feature.

| Area | MADFilter 1.0.0.3 | MADFilter Reloaded 2.1.1 | Windows decoder (`mp3dmod.dll`) |
|---|---|---|---|
| Integration | Native x86 DirectShow filter | Native x86 DirectShow filter | DMO via the DirectShow DMO Wrapper; MFT on applicable Windows versions |
| Decoder core | Embedded libmad; preserved header reports 0.15.0 (beta) | Statically linked Tenacity libmad 0.16.4 | Microsoft component (`mp3dmod.dll`); internals not inspected |
| Compressed formats | MPEG audio through the historical libmad wrapper; full format coverage not requalified | MPEG-1/2/2.5 Layers I, II and III | Microsoft documents MPEG-1 and MPEG-2 Layer III (MP3) |
| PCM output | 16-bit stereo; duplicates mono into both channels | Signed 16-bit PCM, mono or stereo at source rate | Documented DMO output includes 8/16-bit PCM, source rate/channels, and optional mono/downsampling; floating-point output is an MFT feature |
| Decoder state | File-static stream, frame and synthesis state shared by filter instances | Decoder state and buffers owned by each instance | Internal state ownership not evaluated here |
| Fallout/Oblivion policy | No executable-name policy found in inspected source | Recognizes Fallout 3, New Vegas and Oblivion; applies scoped timestamp/continuation policy | No equivalent host-name policy described in the cited Microsoft documentation; internal behavior not evaluated |
| Split input and format changes | Not qualified against the current boundary and format-change regressions | Retains split headers/partial frames; checks decoded rate/channels and negotiated PCM format | Not run through the same regression harness |
| Damaged audio and recovery limits | Historical libmad recovery loop; not qualified against the current timeline tests | Bounded recovery, scan/carry/frame budgets and replacement silence for recoverable damaged frames | Recovery and timeline behavior not compared with the current harness |
| Registration and selection | `regsvr32`/`regsvr32 /u`; source registers `MERIT_PREFERRED + 0x2E90000` | Four batch entry points and x86 helper; normal merit or preferred merit + 1; optional session cleanup | Windows component; actual graph selection depends on available filters, media types and merit |
| Installation | Separate MADFilter package and registration | Self-contained Windows x86 package; no libmad or VC runtime DLL download | No MADFilter package required to use the Windows component |
| Validation recorded for this release | No matched current game or automated retest | CTest 4/4 (expanded regressions), 198 decoder rate/chunk cases, 200 fuzz cases, 16 batch checks, and a scoped Fallout 3 GOTY play session plus 32-bit in-process load verification on 2.1.1 (2.1.1 New Vegas/Oblivion retests pending); prior 2.1.0 Fallout 3/New Vegas sessions | No matched current game or automated retest |
| Windows qualification | Historical package; current OS compatibility not requalified | Targets XP through 11; scoped runtime checks passed on Windows 11 only | Availability and behavior depend on Windows version and installed components; not qualified by this release |

No matched quality, CPU-time, latency, or long-session reliability benchmark
establishes a winner among these three. The matrix describes implementation,
documented capabilities and test scope, rather than measured audio superiority.
Module presence alone does not establish which component decoded a particular
stream. See [Working with Codecs](https://learn.microsoft.com/en-us/windows/win32/directshow/working-with-codecs)
for Microsoft's discussion of the different codec forms and system-dependent
filter inventory.

<a id="security-and-validation"></a>
## Security and validation

The decoder executes in the host process without a sandbox. First-party build
targets use warnings as errors, stack checks, SafeSEH, DEP, ASLR, and CFG.
Vendor libmad has stack/CFG mitigations without the first-party warning policy.
AddressSanitizer instrumentation covers first-party code, not all vendor code.
The binaries are not Authenticode-signed.

Targeted regression tests establish the reproduced fixes. There has been
no sustained coverage-guided campaign or independent security audit. Short
successful game sessions are compatibility observations, not security proof.

Release snapshots exclude internal maintainer notes, game media, raw traces, dumps, symbols, local tools,
build caches, credentials, and agent state. The package audit checks entry bytes,
ZIP CRCs, file links, hashes, and known private-path/credential patterns. Legal
attribution is retained. Pattern checks cannot prove absence of every secret.
ZIP hashes are supplied in `SHA256SUMS.txt`; they change when package docs change.
