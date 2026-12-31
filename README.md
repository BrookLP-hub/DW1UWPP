# DW1UWP

Xbox Series S Dev Mode / UWP porting project for **Digimon World 1**,
US NTSC `SLUS-01032`. The current probe is game-code-free. The selected foundation is **Option 1** from
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): `dw_decomp` plus the
`dw1-silicon`/`dw-vita` design, with original host code kept proprietary and
private.

## Phase 1 status

The current app is a **runtime and hardware-graphics smoke probe**, not a game
and not an emulator. It contains no disc image, extracted game data, recompiled
game code, mods, or HD assets. It activates a 1920x1080 `SwapChainPanel`, creates
a hardware-only D3D11 device and a composition swapchain, clears every frame to
RGB `(32, 96, 160)`, and completes the first `Present` before runtime checks:

- hardware D3D11 device creation, with no WARP fallback;
- composition swapchain creation and repeated `Present` with a frame counter;
- writable/readable `LocalState`;
- local `SLUS-01032` BIN/CUE identity, CRC32, SHA-1 and ISO9660 boot-name checks;
- memory information and the UWP memory limit;
- `Windows.Gaming.Input.Gamepad` enumeration;
- creation of the automation result file.

- **[Inspected/Linux]** Sources, manifests, assets, workflow, and privacy rules were
  statically checked in the sandbox. Portable disc/hash tests pass normally and with
  ASan/UBSan; the new UWP disc path still needs its own CI and Xbox evidence.
- **[CI/Windows]** [Run 52917326653](https://github.com/BrookLP-hub/DW1UWPP/actions/runs/52917326653)
  compiled, packed, signed, and published code commit `0452a35` as non-draft
  release `dw1-0452a35`. All five published assets were downloaded again and
  every `SHA256SUMS.txt` entry verified. Package version: `0.1.10.0`.
- **[Xbox]** Homedroid selected `dw1-0452a35` automatically, installed and
  launched it, and collected the result, log, and screenshot. The log records
  hardware D3D11 feature level `0xb000`, a 1920x1080 composition swapchain, and
  `PRESENT count=60` before app stop. The final result was
  `DW1UWP-RUNTIME-OK memoryLimitMB=5120 gamepads=0 localState=PASS graphics=PASS presentCount=3`.
- **[Xbox]** Device Portal saved
  `/storage/emulated/0/XboxLogs/dw1/dw1-dw1-0452a35-1798699341580.png`; the previous
  screenshot error `0x80070057` did not recur. The user visually confirmed a
  completely solid blue image in RGB `(32, 96, 160)` on 2026-12-31.
- **[Xbox]** A VCLibs installation check returned `0x80073D02` because Dev Home
  had resources in use; the existing framework was reused and MSIX installation
  succeeded. Bounded update-retry handling remains open. No controller input,
  audio, game code, or gameplay has been verified.

A successful build, automation `ok=true`, or frame counter must never be
described as proof that the game runs.

## Result contract

The package identity is `BrookLP-hub.DW1UWP`, the publisher is
`CN=DW1UWP Dev`, and release tags use `dw1-<shortsha>`. The app writes these
files to its own `LocalState`:

| File | Purpose |
| --- | --- |
| `dw1.log` | Timestamped stage markers and diagnostics; collected through the authenticated Device Portal |
| `dw1-result.txt` | Final `DW1UWP-RUNTIME-OK ...` or `DW1UWP-FATAL: <reason>` marker |
| `dw1-disc-result.json` | Local BIN/CUE size, sector count, CRC32, SHA-1, boot name and error result |
| `dw1-write-test.tmp` | Small LocalState write/read probe artifact |
| `dw1-probe-mode.txt` | Optional automation mode file; `boot` is reserved for Phase 2 |

Graphics initialization logs `D3D11-INIT`, `SWAPCHAIN-OK`, `PRESENT count=N`, and
`DW1UWP-GRAPHICS-OK` only after a successful hardware `Present`. The current engine
branch also streams `LocalState/discs/` locally and writes `dw1-disc-result.json`;
it never reads the 381 MB BIN back through Device Portal. The final marker has the
form `DW1UWP-RUNTIME-OK ... localState=PASS disc=PASS graphics=PASS presentCount=N`.
Any initialization or disc-verification failure writes `DW1UWP-FATAL: <reason>`
instead. A screenshot failure is reported separately and is not relabeled as proof
or disproof of presentation without inspecting these markers.

The manifest declares `expandedResources` for Xbox game mode. It deliberately
does **not** declare `codeGeneration` or a network listener capability: Phase 1
has no JIT, no runtime code generation, and no broad LAN listener. Logging is
collected from `LocalState` through the authenticated Device Portal.
The x64 VCLibs framework is verified, bundled with the release, and declared as
a package dependency.

## Dev Mode signing — no local setup

Each Windows CI build creates a new self-signed certificate directly on the
runner. Its private key is **non-exportable** and the certificate is removed
from the runner certificate store in `finally` cleanup. No PFX, password,
signing secrets, Android shell, or trusted Windows PC is required. Only the
public `DW1UWP-dev.cer` is exported with the build artifacts; the SCUWPP
signing identity is not reused.

This is deliberately a **Dev Mode-only, ephemeral identity**, not a persistent
release identity. Every build has a different certificate, so the matching
public CER must be installed together with that build. A persistent identity
for wider distribution would require a separate, explicitly approved design.

## Build

The workflow [.github/workflows/dw1-build.yml](.github/workflows/dw1-build.yml)
runs on `windows-latest` for pull requests (artifacts only) and via manual
`workflow_dispatch`. For manual builds, leave `publish_release=false` for an
artifact-only build. Set it to `true` only for an intentional non-draft
`dw1-<shortsha>` release containing the MSIX, public CER, VCLibs, build info,
and `SHA256SUMS.txt`.

A local Windows build uses the same ephemeral signing path and needs no
certificate environment variables:

```powershell
& app\scripts\build-windows.ps1 `
  -RepoRoot (Get-Location) `
  -OutDir "$PWD\app\build\layout" `
  -PackageBuild 1
```

The build uses the Windows SDK `midlrt`, `cppwinrt`, `makeappx`, and `signtool`;
compiles with MSVC `/MD`, `/APPCONTAINER`, and `WINAPI_FAMILY_APP`; links the
Store CRT; verifies the Microsoft VCLibs signature; and scans the final layout
for prohibited game assets.

## Xbox and Homedroid

After the sc-console DW1 profile is deployed, its endpoints are:

- `GET /api/dw1/status`
- `POST /api/dw1/run`
- `POST /api/dw1/settings`

The profile watches non-draft `dw1-<shortsha>` releases in
`BrookLP-hub/DW1UWPP`, verifies asset SHA-256 digests, uses the shared FIFO
Xbox lock, installs only the DW1UWP target, polls `dw1-result.txt`, and stores
logs/screenshots under `/storage/emulated/0/XboxLogs/dw1/`. Because this
repository is private, the phone needs a read-only GitHub token in
`DW1_GITHUB_TOKEN` or `dw1GithubToken`; the token is never logged and is not
forwarded to download redirect hosts. Normal mode uses a
90-second budget with screenshots at 20/60 seconds; `boot` mode is reserved for
Phase 2 and uses the 900-second budget.

The Homedroid MCP connection can inspect the existing `sc-console` deployment,
its logs, and files, and can redeploy it after an approved merge. It does not
make `ok=true` equivalent to visible output, audible sound, controller-driven
gameplay, or a playable game.

## Hard rules

- Never commit or package DW1 ROMs, ISOs, BINs, CUEs, extracted assets, mods,
  videos, or other game content.
- Keep the repository and releases private once built code contains game code.
- Use separate DW1UWP identity, tags, logs, saves, and automation state; only
  the FIFO Xbox lock is shared with SCUWPP.
- Label every result `[Inspected]`, `[CI/Windows]`, or `[Xbox]` and attach it
  to an exact commit/package hash.
