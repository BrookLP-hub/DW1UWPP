# DW1UWP

Private Xbox Series S Dev Mode / UWP porting project for **Digimon World 1**,
US NTSC `SLUS-01032`. The selected foundation is **Option 1** from
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): `dw_decomp` plus the
`dw1-silicon`/`dw-vita` design, with original host code kept proprietary and
private.

## Phase 1 status

The current app is a **runtime smoke probe**, not a game and not an emulator.
It contains no disc image, extracted game data, recompiled game code, mods, or
HD assets. It activates a small UWP window, starts work only after activation,
and checks:

- writable/readable `LocalState`;
- memory information and the UWP memory limit;
- `Windows.Gaming.Input.Gamepad` enumeration;
- creation of the automation result file.

**Verification label: [Inspected].** The sources and manifests have been
statically inspected in the sandbox. No Windows CI build or physical Xbox run
has been performed yet. A successful build, automation `ok=true`, or frame
counter must never be described as proof that the game runs.

## Result contract

The package identity is `BrookLP-hub.DW1UWP`, the publisher is
`CN=DW1UWP Dev`, and release tags use `dw1-<shortsha>`. The app writes these
files to its own `LocalState`:

| File | Purpose |
| --- | --- |
| `dw1.log` | Timestamped stage markers and diagnostics; collected through the authenticated Device Portal |
| `dw1-result.txt` | Final `DW1UWP-RUNTIME-OK ...` or `DW1UWP-FATAL: <reason>` marker |
| `dw1-write-test.tmp` | Small LocalState write/read probe artifact |
| `dw1-probe-mode.txt` | Optional automation mode file; `boot` is reserved for Phase 2 |

The manifest declares `expandedResources` for Xbox game mode. It deliberately
does **not** declare `codeGeneration` or a network listener capability: Phase 1
has no JIT, no runtime code generation, and no broad LAN listener. Logging is
collected from `LocalState` through the authenticated Device Portal.
The x64 VCLibs framework is verified, bundled with the release, and declared as
a package dependency.

## One-time signing setup

Run this on a trusted Windows machine with GitHub CLI authenticated. It creates
a new self-signed identity, sends the PFX and password directly to GitHub
Actions secrets, and keeps the local password file outside the repository:

```powershell
& tools\setup-signing.ps1 -Repo 'BrookLP-hub/DW1UWPP'
```

The script does not print the password or private key. Protect the output
directory and never commit `*.pfx`, `*.p12`, `password.txt`, or the CER. The
SCUWPP signing identity is not reused.

## Build

The workflow [.github/workflows/dw1-build.yml](.github/workflows/dw1-build.yml)
runs manually on `windows-latest`. Leave `publish_release=false` for an
artifact-only build. Set it to `true` only for an intentional non-draft
`dw1-<shortsha>` release containing the MSIX, public CER, VCLibs, build info,
and `SHA256SUMS.txt`.

For a local Windows build:

```powershell
$env:DW1UWP_PFX_PATH = 'C:\private\DW1UWP-dev.pfx'
$env:DW1UWP_PFX_PASSWORD = '<local-password>'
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
