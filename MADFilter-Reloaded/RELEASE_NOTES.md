# MADFilter Reloaded 2.1.1

Patch release dated 2026-12-31. One x86 build targets Windows XP through Windows 11.
Expanded automated verification and a scoped Fallout 3 GOTY session completed on
Windows 11; fresh New Vegas/Oblivion retests and legacy-Windows runtime testing
remain pending.

## 1. What changed

This patch release fixes 12 defects found during a full post-2.1.0 code audit
while preserving Fallout 3 / New Vegas / Oblivion `BSAudio` policy, generic
DirectShow compatibility, the four batch entry points, and the single XP-through-11
x86 build (`v141_xp`, static CRT).

- **Decoder stability:** stopped shorter tentative false-positive sync headers
  inside an opening frame payload from discarding frame 0 across chunk
  boundaries; fixed signed overflow/inverted clipping in `mad_fixed_to_s16`;
  cleared stale Layer III bit-reservoir metadata on soft resync.
- **DirectShow streaming & thread safety:** raised `Receive()` carry draining to
  32 bounded 64-frame outputs per call (preventing `VFW_E_BUFFER_OVERFLOW` on
  valid low-bitrate or large-chunk streams without changing short-clip behavior);
  propagated downstream `S_FALSE` in `Receive()` and `EndOfStream()`; removed
  the `BeginFlush()` data race on diagnostics and discontinuity flags; cleared
  stale buffered audio on `Stop()`, generic `EndFlush()`, and seek-to-EOF
  `EndOfStream()`.
- **Format & diagnostics hygiene:** fixed phantom post-reset diagnostic error
  events; switched executable recognition to locale-independent ASCII matching
  (for `Oblivion.exe` on Turkish locales); preserved larger downstream allocator
  properties; cleared stale formats on `BreakConnect()`.
- **Registration helper (`MADFilterRegister.exe`):** hardened registry string
  reads, added real WOW64 64-bit fallback plus `File:` and `Merit:` output in
  `/status`, added forward-slash/relative-path support and `Ctrl+C` cleanup in
  `/launch`, fixed non-ASCII path output, enabled case-insensitive flags,
  corrected missing-DLL `/unregister` messaging, and updated the version banner.
- **Utilities, tests, and dependency header:** fixed `BoundedBuffer` guard
  zeroing and null-allocation `free_space()`, updated `madfuzz` and `maddec_test`,
  and fixed `libmad/include/mad.h.in` so generated `mad.h` reports `0.16.4`
  instead of inheriting the parent project version.

## 2. What passed

The single x86 2.1.1 release build (`v141_xp`, static CRT) passed all four CTest
suites on Windows 11 (`boundary_test` 64/64, `register_test`, `filter_load_test`,
`filter_sample_test` including regressions for all new fixes), 18 generated
sample-rate/channel fixtures (198 offset/chunk cases), 200 fuzz corpus cases plus
a midstream format-change fuzz check, and 16 isolated batch checks. PE/import
inspection confirmed x86 (`0x014c`), OS/subsystem `5.1`, and imports limited to
`ADVAPI32.dll`, `KERNEL32.dll`, `ole32.dll`, and `SHELL32.dll` (no modern VC
runtime or API-set DLLs).

## 3. Game checks and remaining limits

A 2.1.1 Steam Fallout 3 GOTY (`1.7.0.4`, AppID `22370`) play session ran for
about 10m39s on Windows 11 through packaged `Run-Game.bat` with diagnostic file
logging off. It received positive overall feedback, produced zero matching
Application crash events (`1000`/`1001`), and passed independent dual-view
registry cleanup (`/status`: `NOT REGISTERED`). Because that first monitor ran
in 64-bit PowerShell (which only enumerates WOW64 host modules and returned a
`null` `Start-Process` exit code under PS 5.1), a follow-up 32-bit `SysWOW64`
PowerShell verification run (~45s) confirmed `MADFilterReloaded.ax` loaded
in-process with matching SHA-256 (`25207EC0…`, 108 modules observed), launcher
exit `0`, zero crash events, and clean dual-view unregistration. Note that
module observation does not inspect DirectShow graph topology or PCM delivery.

Earlier 2.1.0 binaries completed scoped Fallout 3 (~54 minutes) and New Vegas
(~12 minutes) sessions on Windows 11 with confirmed filter module loading,
exit 0, and verified cleanup. Fresh 2.1.1 New Vegas and Oblivion sessions,
long sessions, other computers, every gameplay scenario, mod-manager/GECK
integrations, and older Windows versions (XP/Vista/7/8/10) remain unconfirmed.

Use `Register.bat`, `Unregister.bat`, `Status.bat`, and `Run-Game.bat`.
Register uses preferred priority. Use **Run as administrator** for registration
changes.

## 4. Release packages

- `MADFilter-Reloaded-2.1.1-Windows-x86.zip`: the single XP-through-11 filter,
  helper, batch scripts, instructions, technical reference, license, and notices.
- `MADFilter-Reloaded-2.1.1-source.zip`: project source and notices, without
  historical reference folders or vendored dependencies.
- `MADFilter-Reloaded-2.1.1-dependency-source.zip`: the matching libmad source
  snapshot (with the `mad.h.in` version-macro fix), including its original
  license and notices.
- `SHA256SUMS.txt`: checksums for all three archives.

The Windows package remains self-contained. libmad and the C/C++ runtime are
statically linked; no separate dependency DLL or source download is needed for
playback. Only developers need both source archives.

Follow [HOW_TO_USE.md](https://github.com/MSIVST/MADFilter-Reloaded-Public/blob/v2.1.1/MADFilter-Reloaded/HOW_TO_USE.md)
for setup and [Technicals.md](https://github.com/MSIVST/MADFilter-Reloaded-Public/blob/v2.1.1/MADFilter-Reloaded/Technicals.md)
for exact test results.
Internal investigations and maintainer notes are excluded from all archives.
