# DW1UWP — Architecture Decision Record (ADR)

**Status:** Phase 0 complete — **Decision: Option 1** (see §4). Phase 1 runtime and
hardware-graphics verification is complete on Xbox. Phase 2 local disc identity,
CRC32/SHA-1 and ISO9660 boot-name verification is complete on Xbox; the Option-1
engine vertical slice is stopped at the mandatory privacy gate. See
[ENGINE_BOOT.md](ENGINE_BOOT.md).
**Date:** 2026-12-31
**Decided by:** user, 2026-12-31 (Option 1; own code proprietary/no license; fully private project)
**Target:** Digimon World 1 (PS1, US NTSC `SLUS-01032`, Redump raw 2352-byte BIN/CUE,
CRC32 `E6FDD00E`, SHA-1 `5611645da66183e30d11fb6c11a2784ff47e1fdb`) on
**Xbox Series S (Dev Mode / UWP)**.
**Goal:** Native running with support for existing mods (Vice 2.2, Maeson 1.09a,
Digimon World 1.5, HD textures) **and** an own W^X-safe mod loader (`pack.toml` content packs).

---

## 1. Verified source basis (researched directly, not guessed)

### 1.1 Disc identity — confirmed match

`Lordsouth/psx-recomp-port` `DISC.md` and `game.toml` pin the **exact same disc**:
`.bin` size **381,771,936 bytes**, SHA-1 **`5611645da66183e30d11fb6c11a2784ff47e1fdb`**,
serial `SLUS-01032`. This is the user's Redump. Both candidate options therefore target
bit-identical input data.

### 1.2 License audit (decision-critical)

| Repo | Role | License | Verdict |
|---|---|---|---|
| `jype0/dw_decomp` | Matching decompilation of DW1 | **MIT** | Clean foundation |
| `jype0/dw_decomp_pc` | PC companion (mirror of dw_decomp) | **MIT** | Clean |
| `loafykitten/dw1-silicon` | Native-port template (DW2-PC pattern) | **Apache-2.0 / MIT** | Clean |
| `danicannt/dw-vita` | Vita port, `.dw1hd` pack concept, known-issues log | **none** (all rights reserved) | Read-only reference; do not copy code |
| `SydMontague/DW1-SydPatches` | C++ patching / RE basis for decomp names | **none** | Read-only reference |
| `RetroPortingToolKit/psxrecomp` | Static recompiler framework | **PolyForm Noncommercial 1.0.0** | OK for private non-commercial use; derivatives must share the same license |
| `Lordsouth/psxrecomp` (fork `feat/dw15-mod`) | DW1-capable psxrecomp fork | **PolyForm Noncommercial 1.0.0** | Same as upstream |
| `Lordsouth/psx-recomp-port` | DW1 game project on psxrecomp (widescreen, 60 fps, rewind, DW1.5 toggle, `pack.toml`, `.psxmod`) | **none** (all rights reserved) | Legal ambiguity to fork/modify — must be clarified |
| `jajdp/bloody-roar-2-xbox` | Proven psxrecomp→UWP recipe (13 patches + WinRT entry) | **PolyForm Noncommercial 1.0.0** | Same license family as psxrecomp |
| `izzy2fancy/duckstation-uwp` | UWP reference (ReleaseUWP, VCLibs, LocalState) | **GPL-3.0** | Reference only |
| `marcelofrau/xbox-uwp-lab` | Dev Mode limits knowledge base | **GPL-3.0** | Reference only (facts, not code) |
| `Vicen04/Dw1DataAndPatches` | Vice 2.2 data/patches | **none** | Mod content, not code to link |

**Key licensing consequences:**

- **Option 1** builds on **MIT + Apache-2.0** — the cleanest possible foundation. The user's
  own host code and mod loader can be licensed freely (MIT/Apache/proprietary).
- **Option 2** builds on **PolyForm Noncommercial**. This is acceptable for a *private,
  non-commercial* fan project (which this is), but: (a) any derivative of psxrecomp must
  also be PolyForm Noncommercial — the user's own mod-loader code linked against the
  framework could not be MIT/Apache; (b) `psx-recomp-port` itself carries **no license**,
  so forking/modifying it is legally ambiguous even for private use. This must either be
  clarified with the author or avoided by building an independent DW1 game project.

### 1.3 What each option actually is

**Option 1 — `dw_decomp` + `dw1-silicon`/`dw-vita` design.**
The game's MIPS is recovered as matching C (`dw_decomp`, 100% matching) and compiled
natively for x64. The PS1 hardware underneath is replaced by a host layer. `dw1-silicon`
(Apache/MIT) is the template: data packs built from the player's disc, a hash manifest,
overlays linked into one binary, GTE checked against PCSX-Redux. `dw-vita` proves the
concept on weak hardware (PS Vita) and contributes the `.dw1hd` compact HD-pack concept
(~229 MB vs 6.2 GB of loose PNGs) and a known-issues log (1 s area-load freeze,
championships crash/black arena, digivolution background loss). The user writes the UWP
host, the renderer, input, audio, and the mod loader from scratch (using SCUWPP as the
UWP shell template).

**Option 2 — `psxrecomp` + `bloody-roar-2-xbox` recipe + `pack.toml` design.**
`psxrecomp` statically recompiles the MIPS R3000A to C ahead of time; the disc is read on
the player's machine and ~1.8 M lines of C are generated, then compiled. Three execution
tiers: statically recompiled functions, background-compiled overlay shards, and an
interpreter fallback. `Lordsouth/psx-recomp-port` is the existing DW1 game project on this
framework and already ships: widescreen 16:9/16:10/21:9, 60 fps, rewind, the
Brains-overflow battle-freeze fix, a **DW1.5 toggle (42 Digimon, author's own patch file
unchanged)**, **`pack.toml` folder-based content packs**, **`.psxmod` declarative patch
manifests** (guarded `expected`/`replace` byte-writes against `main_exe`/`disc_user`/
`disc_raw`), native C plugins with function-entry/exit/replace hooks, and DuckStation-style
PNG texture packs. `jajdp/bloody-roar-2-xbox` is a proven, measured recipe that applies 13
guarded patches + a WinRT entry point + SDL2-WindowsStore to a psxrecomp game project and
packages/signs a UWP MSIX — tested on a real Xbox Series X since 2026-10-19.

---

## 2. Direct comparison

| Dimension | Option 1 (dw_decomp) | Option 2 (psxrecomp) |
|---|---|---|
| **Foundation license** | MIT / Apache-2.0 — clean | PolyForm Noncommercial — OK private, restrictive for derivatives |
| **DW1 game-project license** | n/a (user writes the host) | `psx-recomp-port` has **no license** — legal ambiguity |
| **Time to first Xbox boot** | Slower — UWP host, renderer, input, audio all written from scratch (SCUWPP shell as template) | Faster — `bloody-roar-2-xbox` recipe exists and is measured on hardware |
| **Vice 2.2 support** | Must reverse-engineer each binary patch and reimplement in C (weeks) | Apply as `.psxmod` guarded disc/`main_exe` byte-patches at build time (addresses known) |
| **Maeson 1.09a support** | Same — reimplement in C | PPF/xdelta → apply to disc image before recompile, or as `.psxmod` patches |
| **DW 1.5 support** | Port 42 Digimon + logic to C source (weeks) | **Already built in** as a toggle in `psx-recomp-port` |
| **Own `pack.toml` mod loader** | Build from scratch on a clean MIT base | `pack.toml` content-pack system **already exists** in `psx-recomp-port`; extend it |
| **HD textures** | Build using `.dw1hd` concept (compact archive) | DuckStation-style PNG packs exist; need compression + LRU + RAM cap for Xbox |
| **Renderer on Xbox** | User integrates Mesa-UWP WGL (proven in SCUWPP) | Recipe defaults to **software rasterizer** (no GL in AppContainer per its finding) — but SCUWPP proved Mesa-UWP WGL *does* work, so this can be upgraded |
| **SDL version** | SDL3-UWP (SCUWPP-proven) | Recipe uses **SDL2** WindowsStore ("SDL3 has no WinRT backend" — contradicts SCUWPP's SDL3-UWP success; needs reconciliation) |
| **Series S specifically** | SCUWPP proved the shell on Series S | `bloody-roar-2-xbox` **never tested on Series S** (Series X only); software renderer + half RAM budget is a risk |
| **W^X / JIT** | No runtime JIT needed (native C); mod loader is data-only + optional interpreted Lua | No runtime JIT for the static tier; overlay autocompile disabled on console (no `CreateProcess`); interpreter fallback is W^X-safe |
| **Long-term control** | Full source-level control of every line | Dependent on framework + game-project upstreams |

---

## 3. What is adopted 1:1 from SCUWPP (regardless of option)

The following SCUWPP infrastructure is reused unchanged. SCUWPP itself is **not** modified.

### 3.1 UWP shell & build (from SCUWPP PR #2 / `spike1` + `spike4`)

- **Phase 1 uses the simple Spike-1 code-only XAML/C++/WinRT activation host** for the
  runtime smoke probe; the non-XAML SDL3 renderer remains a later graphics-phase task.
  Both use MSVC `cl.exe /APPCONTAINER`, `/DWINAPI_FAMILY=WINAPI_FAMILY_APP`, `/std:c++20`,
  `WindowsApp.lib` and the **App Container CRT** (`vcvarsall x64 uwp` →
  `msvcp140_app.dll` etc.).
- **`AppxManifest.xml` pattern**: `Identity` (own name/publisher),
  `TargetDeviceFamily Windows.Universal (Min 10.0.19041.0)`,
  `<PackageDependency Name="Microsoft.VCLibs.140.00" …>`,
  `<rescap:Capability Name="expandedResources" />` (+ `codeGeneration` only if a JIT is
  ever needed — see W^X below). SCUWPP also used `privateNetworkClientServer` for its
  optional LAN sidecar; DW1 Phase 1 intentionally omits that capability and uses only
  the authenticated Device Portal pull from `LocalState`, with no broad listener.
- **Dev Home `App type: Game`** for the 5120 MB memory governor (vs ~1 GB App Mode).
- **GitHub Actions `windows-latest` build**: pull-request builds are artifact-only; manual
  `workflow_dispatch` has `publish_release` (default `false`) and **no signing secrets or
  local setup**. The release step requires both manual dispatch and explicit opt-in. Each run
  creates a fresh self-signed `CN=DW1UWP Dev` certificate with a **non-exportable** private
  key, signs via `makeappx pack` + `signtool sign /fd SHA256 /sha1`, exports only the public
  `.cer`, and removes the certificate/private key in `finally` cleanup. This ephemeral
  identity is **Dev Mode only**: every build needs its matching CER installed and is not a
  persistent release identity. VCLibs framework + SHA-256 are attached to a non-draft
  release. The historical SCUWPP signing key is not reused.
- **Hash-pinned dependency fetch at build time** (Corretto-style): every external archive
  verified by SHA-256 before use; no binaries committed.
- **Forbidden-asset scan** of the final layout before packing (no ISO/BIN/CUE/ROM/
  extracted assets/gfx/mods in the MSIX).

### 3.2 Renderer direction (current DW1UWP evidence)

- **Hardware D3D11 + XAML composition swapchain** is the proven DW1UWP path. Release
  `dw1-0452a35` reached 60 hardware `Present` calls on Xbox Series S and produced a
  user-confirmed solid-blue Device Portal screenshot.
- Desktop OpenGL/Mesa is **not** inherited by DW1UWP. SCUWPP and its ANGLE/Mesa setup
  remain untouched; any future ANGLE use would require a separate decision.
- The later PS1 software GPU will present its frames through the existing D3D11 host.
- Store CRT (`*_APP.dll`) only; never rename/substitute a desktop CRT DLL.

### 3.3 sc-console test-runner contract (from `Vibe-Brook-Public/sc-console`)

- **Own app identity `DW1UWP`**, own release tag `dw1-<shortsha>`, own log folder
  `/storage/emulated/0/XboxLogs/dw1/`, own `sc-console` profile — sharing only the
  **FIFO Xbox lock** so probes never overlap.
- Autoloop contract: poll GitHub (initial 30 s, then minutely) → fetch FIFO lock →
  verify SHA-256 of MSIX/CER/VCLibs → stop only the target app via Device Portal →
  install VCLibs/MSIX/CER → verify package registration (an install "Success" is not
  proof) → launch → poll result file in `LocalState` every 2 s → pull logs & screenshots
  to `/storage/emulated/0/XboxLogs/dw1/`.
- **Normal mode:** 90 s budget, screenshots at 20/60 s. **Boot mode:** up to 900 s,
  screenshots at 20/60/180/600/840 s. Pause after 3 failed attempts per day per tag.
- **Result markers:** `DW1UWP-RUNTIME-OK`, `DW1UWP-FATAL: <reason>`,
  `DW1UWP-BOOT-PASS`, `DW1UWP-BOOT-FAIL`, `DW1UWP-MOD-ERROR`. Terminal markers abort the
  run immediately; `ok=true` means only "automation finished", never "game runs".
- **Evidence labels** `[Inspected]` / `[CI/Windows]` / `[Xbox]`, every claim attached to
  an exact tag + package SHA-256. Machine evidence (frame counter, pixel readback,
  `AL_PLAYING`) is never equated with human acceptance (visible title, audible sound,
  controller-driven gameplay).

### 3.4 UWP platform constraints (from SCUWPP `LESSONS-LEARNED.md` + `xbox-uwp-lab`)

- `InstalledLocation` is read-only → saves/mods/logs/discs/HD-packs exclusively in
  **`LocalState`** (per-mod-profile subfolders).
- **Activate first, then heavy work**: `CoreWindow::Activate()` immediately; disc
  extraction/asset scans/shader compiles on a background worker while the UI thread pumps
  events and presents a splash frame.
- **Gate every `OutputDebugString` behind `IsDebuggerPresent()`** (tile-launch silent-kill
  trap); use `_IONBF` (not `_IOLBF`) for log streams; redirect stderr via
  `CreateFile2FromAppW` → `_open_osfhandle` → `_dup2`.
- **Log sidecar from day 1** to writable `LocalState` (+ optional LAN stream); bounded
  stage markers around every risky operation.
- **Input**: XInput / `Windows.Gaming.Input` only (`HAVE_DINPUT_H 0`); enumerate
  `Gamepad::Gamepads` at startup (the `GamepadAdded` event does not fire for
  already-connected pads); handle B-button/back so it does not minimize.
- **Display**: `CoreWindow` always reports 1920×1080 → query
  `HdmiDisplayInformation::GetCurrentDisplayMode()` after `Activate()`.
- **Audio**: SDL3-uwp WASAPI deadlocks on Xbox → native synchronous **XAudio2** with a
  ≥48 ms ring and closed-loop dynamic rate control (`SetFrequencyRatio`). (SCUWPP's
  OpenAL-Soft/WASAPI path passed the isolated API test on Xbox; final choice is an
  Phase-3 decision.)
- **No** external DLL loading (`LoadPackagedLibrary` only), no GDI, no DirectSound, no
  DirectInput, no dbghelp, no console APIs, no `timeBeginPeriod` (use QPC +
  `CreateWaitableTimerExW` high-resolution).
- **8 MiB thread stack** (`<StackReserveSize>8388608</StackReserveSize>`) to avoid the
  default 1 MiB silent overflow.
- **W^X**: no RWX, no `RX→RW` re-protection (fails on retail Xbox). The mod loader is
  **data-only** (`pack.toml` + assets) plus optionally an **interpreted** scripting
  language (Lua/QuickJS) — never native code load, never runtime codegen. This satisfies
  W^X by construction and needs no `codeGeneration` capability.

---

## 4. Decision (final, supersedes the earlier recommendation)

**Decided: Option 1 — `dw_decomp` + `dw1-silicon`/`dw-vita` design.**

- **Foundation:** `jype0/dw_decomp` (MIT, 100% matching decompilation of SLUS-01032) as the
  game-logic source; `loafykitten/dw1-silicon` (Apache-2.0/MIT) as the native-port template
  (data packs from the player's disc, hash manifest, overlays linked into one binary, GTE
  validated against PCSX-Redux); `danicannt/dw-vita` as read-only reference for the
  `.dw1hd` compact HD-pack concept and the known-issues checklist. No code is copied from
  the unlicensed repos (`dw-vita`, `DW1-SydPatches`).
- **Own code license:** proprietary / no license. The entire project is **fully private**;
  the user stated licensing is not a deciding factor. Repo and releases stay private once
  built C code contains game code; only a game-code-free build recipe could ever be
  published.
- **Renderer:** hardware D3D11 composition swapchain, proven on the physical target;
  C++/WinRT host and App Container CRT. Desktop OpenGL/Mesa and the
  `bloody-roar-2-xbox` software-rasterizer/SDL2 route are not used.
- **Accepted cost:** Vice 2.2, Maeson 1.09a and DW 1.5 are binary patches and must be
  **ported to source level** (data importer + logic reimplementation against the
  decompilation). This is the largest work package and is scheduled in Phase 4 with
  separate per-profile saves. DW 1.5's 42 Digimon and Vice's bug-fix set are prioritized
  by community demand; `SydMontague/DW1-SydPatches` and `Vicen04/Dw1DataAndPatches` serve
  as address/logic references (read-only).
- **Own mod loader:** built from scratch on the clean MIT/Apache base —
  `LocalState/mods/<id>/pack.toml` + assets + optional interpreted scripting only
  (W^X by construction, no `codeGeneration` capability needed).

**Rejected: Option 2 (`psxrecomp`).** Rationale for the record: fastest time-to-boot and
built-in DW1.5/`pack.toml`, but built on PolyForm Noncommercial with an unlicensed
DW1 game project (`psx-recomp-port`), a software-rasterizer default that contradicts
SCUWPP's Series-S-proven Mesa/DXIL path, SDL2 instead of SDL3, and no Series S testing.
The user chose the clean-license, full-control foundation despite the larger mod-porting
effort.

---

## 5. Answers to the Phase-0 questions (resolved 2026-12-31)

1. **Option:** Option 1 (`dw_decomp` + `dw1-silicon` design).
2. **Own-code license:** proprietary / no license; whole project private. The earlier
   "Condition 1" (license clarification for `psx-recomp-port`) is moot — Option 2 is not
   used.

---

## 6. Phases after approval (summary)

- **Phase 1 (complete):** Separate `DW1UWP` MSIX via `windows-latest` +
  `dw1-<shortsha>` + `sc-console` profile + `DW1UWP-RUNTIME-OK` /
  `DW1UWP-FATAL: <reason>`. Hardware D3D11 presentation and the Device Portal
  screenshot were verified on Xbox with `dw1-0452a35`.
- **Phase 2 (in progress):** Provisioning `SLUS-01032` (2352-byte BIN/CUE) into
  `LocalState/discs/` and local CRC32/SHA-1/ISO9660 verification are complete on
  Xbox with `dw1-30b9257`. Result-JSON collection in sc-console, non-black brightness
  check, audio tick and `DW1UWP-BOOT-PASS` remain; RAM usage and frame counter are
  already logged.
- **Phase 3:** XInput, `OnSuspending` save flush, HDMI resolution, checklist for
  Brains-freeze/championships/digivolution + human visual check on Poco X6/TV.
- **Phase 4:** Separate profiles Clean / Vice 2.2 / Maeson 1.09a / 1.5 (hash check,
  separate saves under `saves/<profile>/`, 128 KB raw memory cards) + compact HD-texture
  loader (`.dw1hd`-style archive, LRU + hard RAM cap ≤ 1 GB).
- **Phase 5:** Own W^X-safe mod loader (`LocalState/mods/<id>/pack.toml`, error isolation
  `DW1UWP-MOD-ERROR`).
- **Phase 6:** Regression tests (Normal 90 s / Boot 900 s) + short provisioning/mod docs.
