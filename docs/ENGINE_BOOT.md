# Option 1 — Engine vertical slice to the first real title frame

**Status:** 2026-12-31, game-code-free foundation verified on Xbox. Hardware D3D11
presentation and local disc verification are complete. This branch adds the portable
disc verifier and native integration recipe. It does **not** compile or package
`dw_decomp` game code.

## 1. Evidence already established

- **[Xbox]** Release `dw1-0452a35`, package `0.1.10.0`, used hardware D3D11 feature
  level `0xb000` and a 1920x1080 composition swapchain. The log reached
  `PRESENT count=60`; the result included `graphics=PASS`.
- **[Xbox]** Device Portal captured a PNG without the former `0x80070057` error.
  The user visually confirmed a completely solid RGB `(32, 96, 160)` image.
- **[Inspected/Linux]** The portable CRC32/SHA-1, CUE, raw-sector and ISO9660
  tests pass normally and with ASan/UBSan. Synthetic images contain no game data.
- **[CI/Windows]** Runs `52919340534` and `52919756451` passed for commit
  `30b925735d75b140719286c831a47d96368444a5`; non-draft release `dw1-30b9257`
  contains package `0.1.13.0`, MSIX SHA-256
  `237cdd98f339f9aaf75bab7092610eccf8ff000cf04d21545c3daedc187b2596`.
- **[Xbox]** Homedroid automatically installed and ran `dw1-30b9257` at
  2026-12-31T07:10:57Z. `/storage/emulated/0/XboxLogs/dw1/2026-12-31T07-10-56-993Z/dw1.log`
  records `DW1UWP-DISC-OK bytes=381771936 sectors=162318 crc32=E6FDD00E`
  `sha1=5611645da66183e30d11fb6c11a2784ff47e1fdb boot=SLUS_010.32`, followed by
  `DW1UWP-RUNTIME-OK memoryLimitMB=5120 gamepads=0 localState=PASS disc=PASS graphics=PASS presentCount=801`.
  The same log reports 34 MB app memory usage and a captured screenshot without
  `0x80070057`.

## 2. Current game-code-free slice

| Path | Purpose |
| --- | --- |
| `native/include/dw1/hash.h`, `native/src/hash.cpp` | Dependency-free streaming CRC32 and SHA-1 |
| `native/include/dw1/file_source.h` | Small random-access source interface shared by UWP and tests |
| `native/include/dw1/disc.h`, `native/src/disc.cpp` | CUE validation, raw 2352-byte sectors, 2048-byte user data at offset 24, Form2 submode at offset 18, ISO9660 and boot-name parsing |
| `app/WindowsFileSource.*` | `CreateFile2`/`SetFilePointerEx`/`ReadFile` random-access implementation for UWP |
| `app/DiscProbe.*` | Streams the local BIN once, verifies size `381771936`, CRC32 `E6FDD00E`, SHA-1 `5611645da66183e30d11fb6c11a2784ff47e1fdb`, CUE pairing and `SLUS_010.32` |
| `tests/disc_tests.cpp` | Standard hash vectors and synthetic ISO/CUE success and failure cases |
| `tests/run-portable-tests.sh` | C++17 build with warnings as errors; no external dependencies |

`RuntimeProbe` performs this work after the first real `Present`, on its existing
background thread. It never reads the BIN through Device Portal. The app writes
`LocalState/dw1-disc-result.json`; the final text marker gains `disc=PASS` only
after all checks succeed. Collecting that JSON in the sc-console result contract
is a separate runner change and is not claimed by this branch yet.

## 3. Exact title-boot target

The inspected US `main()` in `src/main/main.c` performs heap, sound, callback,
graph, framebuffer, pad, CD and memory-card initialization, initializes model,
world-object, TMD, file-queue, font, script, UI, effect, inventory and clock
systems, then loads:

- `\ETCDAT\FI_INFO.TIM` (`MAIN_D_8012CE64`);
- `\ETCNA\TITLE256.TIM` (`MAIN_D_8012CE78`).

A debug title boot may skip only `playMovie(0, 1)` and music initialization after
the required system initialization. It must not replace the game initialization
with a hand-drawn title substitute.

`runLandingScreen()` registers `renderPressStartToContinue()`, fades in, polls the
pad and renders real textured `POLY_FT4` quads. The title uses texture pages at
x=768 and x=896 and CLUT y=480. `config/us/main.ld` also places resident VS and
SHOP objects in the main image; a MAIN-only link is not a valid shortcut.

### Acceptance for the later engine slice

1. Local disc identity and ISO9660 reads pass on Xbox.
2. The unmodified game initialization reaches `runLandingScreen()` without an
   unexpected trapping SDK stub or unbounded CD/movie wait.
3. A genuine game-generated title frame is presented through the existing D3D11
   host and logged with a new explicit title-frame marker and frame counter.
4. Device Portal captures that frame and a human confirms the actual title art,
   not a solid-color probe.
5. The boot run remains inside the 900-second budget and can be repeated.

A blue clear screen, `ok=true`, a compiled binary or a frame counter alone does
not satisfy these criteria.

## 4. Source pin and provenance decision

Inspected revisions:

- `jype0/dw_decomp` `main`: `aaf69a4` (`Invert EFE comparison function names`), MIT.
- `loafykitten/dw1-silicon` `phase0`: `f34f337`, Apache-2.0 OR MIT.
- Its `decomp` gitlink is **`b6850fe78d3da63bac6faeaa009dd21c85cc6395`** from
  `loafykitten/dw_decomp`, whose `dw1-native` branch points to the same commit.
  This is a merge into `p9-cup`, not upstream `main`.

The silicon fork contains native ABI and game-code fixes developed for its port.
Before choosing our engine pin, compare that patch set with current upstream and
record each required patch and its provenance. Do not assume upstream `main` is a
drop-in replacement and do not copy silicon's macOS `#define long int` workaround:
Windows x64 already has a 32-bit `long`.

Upstream trees can also contain Metrowerks startup code, game text and initialized
retail data. `_psstart.c` is excluded because the UWP host owns startup. Generated
text, CP932-transformed sources, overlay data and disc-derived packs stay in a
gitignored build directory. No code is copied from unlicensed `dw-vita` or
`DW1-SydPatches`.

## 5. Planned private engine file map

```text
app/                         existing UWP activation, logging and D3D11 presentation
native/include/             forced native header and platform replacements
native/src/platform/        memory, CD, pad, GPU, GTE, SPU, timer and file adapters
native/src/host/            game entry, frame presentation, result JSON and later WASAPI
native/tools/               US source lists, text generation, CP932 and overlay manifests
upstream/dw_decomp/         pinned submodule only after the privacy decision
packs/                      gitignored build-time disc/mod-derived data only
tests/                      portable disc tests plus later GTE/GPU oracle checks
```

Initial MSVC bring-up must be conservative (`/Od`, `/Ob0`, `/Oi-`, `/Gy` were the
current candidates) and compare behavior before optimization. The PS1 Makefile and
its MIPS flags are not an MSVC build recipe. K&R C, unprototyped calls, pointer to
32-bit-integer casts, fixed PS1 addresses, struct layout, overlay reset lifetime,
`setjmp`/`longjmp` and compiler-generated libc calls need an explicit audit.

The PS1 RAM stand-in, scratchpad and GPU packet links need checked address
translation. No low-address mapping trick is assumed to work in AppContainer.
The host remains W^X-safe: no JIT, no RWX and no external mod DLLs.

## 6. Mod attachment remains later and separate

Clean, Vice 2.2, Maeson 1.09a and DW1.5 are separate profiles, not a stack of
binary patches. Their data/logic importers and `saves/<profile>/` directories come
after the clean title boot. The own loader remains data-only under
`LocalState/mods/<id>/pack.toml`, with validation, error isolation through
`DW1UWP-MOD-ERROR`, and optional interpreted scripting only. HD textures require a
compact archive, LRU and a hard RAM cap of at most 1 GB.

## 7. Privacy gate — mandatory stop

This repository and its releases are public only while they remain game-code-free.
**Stop and ask before any of the following:**

- adding `dw_decomp` or fork source as a submodule or copied source;
- compiling game code in this repository's CI;
- adding generated game text, extracted assets or disc-derived packs;
- creating an artifact or release containing compiled game code.

The required decision is whether to make the repository and all subsequent
releases private, or to keep publishing only a game-code-free build recipe. No
commercial BIN/CUE, mod content or HD content may be committed in either case.
