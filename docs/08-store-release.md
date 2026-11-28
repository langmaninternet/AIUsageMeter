# 08. Microsoft Store release (Windows)

How the Windows app is packaged as MSIX and published to the Microsoft Store, mostly automatically, by **Store Release Manager** (`D:\Work\PMI\MicrosoftStoreReleaseManager`, the developer's own tool that already publishes JProject and the PMI apps). Decision: [ADR 0004](adr/0004-store-msix-distribution.md).

## Files

Everything the Store and Store Release Manager need lives in `Win/MSIX/`:

| File | Purpose | Made by |
|---|---|---|
| `Build.cmd` | Release build + tests + MSIX (+ WACK when elevated). Holds the `set "PACKAGE_VERSION=x.y.z.0"` and `set "BUILD_ROOT=..."` lines that Store Release Manager reads and bumps | hand |
| `Package.ps1` | Stages `aum.exe` + `Assets`, writes the version into the manifest, `makepri`, `makeappx pack` (newest Windows SDK) | hand |
| `Package.appxmanifest` | Identity, visual elements, `StartupTask`, `aum.exe` execution alias, `runFullTrust` | hand |
| `STORE_IDENTITY.md` | Identity values from Partner Center (Store ID, PFN…) | human, after reserving the name |
| `Description.md` | **Single source** of the Store listing (English only). Fixed format: Store Release Manager `docs/DESCRIPTION_FORMAT.md` | agent |
| `PrivacyPolicy.md` | Pasted verbatim into Partner Center → Properties → Privacy policy text. Must match what the app really does | agent |
| `Assets/*.png` | Package images (tiles, splash, taskbar `targetsize` plated/unplated) | `Win/scripts/make_icons.py` |
| `01_Poster_2x3_1440x2160.png`, `02_BoxArt_1x1_2160x2160.png`, `03_AppTileIcon_300x300.png`, `04_StoreIcon_150x150.png`, `05_StoreIcon_71x71.png`, `06_Store_Hero_Background_1920x1080.png` | Store listing art, names and sizes expected by Store Release Manager | `Win/scripts/make_icons.py` |
| `MainEn.png` | The one Store screenshot (1920×1080): tray icon + tooltip, **demo numbers only** | `Win/scripts/make_screenshot.py` |

`Win/src/app/aum.ico` (exe icon) is drawn by the same `make_icons.py`. After a product rename: `python Win/scripts/make_icons.py --name "<New name>"`, then update `DisplayName`/`ShortName` in the manifest and `Description.md`.

Store screenshots must never show real usage (AGENTS.md, Security & privacy), so `MainEn.png` is drawn from code; it mirrors the tooltip format of `ui/format.cpp usageSummary()` and the ring colors of `ui/graphics.cpp`. Store Release Manager's automatic screenshot capture (`exe --store-screenshots`, built from a `.vcxproj`) does not apply to this CMake project: it only runs when a screenshot is missing, so keep `MainEn.png` committed.

## Build locations

All intermediate files are outside the repo (AGENTS.md, Build & test):

```
D:\Work\Build\AIUsageMeter\release\        CMake release build (aum.exe, tests)
D:\Work\Build\AIUsageMeter\msix\Package\   staging (deleted after packing)
D:\Work\Build\AIUsageMeter\msix\out\       raw .msix + WACK report
D:\Work\Build\MSIX\AIUsageMeter_<version>_x64.msix   final package (what is uploaded)
```

Store Release Manager deletes `BUILD_ROOT` and the uploaded MSIX after each release; everything is rebuilt next time.

## Building by hand

```powershell
Win\MSIX\Build.cmd              # as a normal user: build, test, MSIX (no WACK)
# "Run as administrator" to also run the Windows App Certification Kit
```

The package is unsigned (the Store signs it). To install it locally, sign it with a test certificate whose subject equals the manifest `Publisher`, or register the staging folder with `Add-AppxPackage -Register AppxManifest.xml` (Developer Mode). ⚠️ needs verification: a local install of the package has not been tested yet.

## Packaged vs plain exe

The same `aum.exe` runs both ways; behavior differs only where Windows requires it:

| Topic | Plain exe | Packaged (MSIX) |
|---|---|---|
| Start with Windows | `HKCU\...\CurrentVersion\Run` | Manifest `StartupTask` `AIUsageMeterStartup` via C++/WinRT (`platform/win_autostart.cpp`); Windows ignores the Run key for packages. The user can also switch it off in Settings > Apps > Startup |
| Reading `~/.claude`, `~/.codex` | direct | direct: `runFullTrust`, and the user profile outside `AppData` is not virtualized |
| `config.json` in `%APPDATA%\AIUsageMeter` | real folder | writes are redirected to the package's private `LocalCache`. ⚠️ needs verification: "Open settings folder" may open the real (empty) folder instead of the redirected one |
| Command line | full path | `aum.exe` execution alias on `PATH` (`aum --status`) |
| Task Scheduler (M3 prime tasks) | full exe path | must start the execution alias, not the `WindowsApps` path (which changes with every version). ⚠️ needs verification in M3 |

The Widgets Board (M2.5) needs package identity: the Store package provides it, so no separate sparse package is needed for Store installs.

## Release pipeline (Store Release Manager)

Store Release Manager knows this project through an entry in its `tools/manual-projects.json` (projects outside the `*MasterWin` layout), copied into `project-mapping.json`:

```json
{ "key": "AIUsageMeter", "name": "AIUsageMeter", "storeProductId": "<after reservation>",
  "identityName": "<Identity Name>", "projectDir": "D:\\Work\\AIUsageMeter",
  "buildCmd": "Win\\MSIX\\Build.cmd", "msixFile": "D:\\Work\\Build\\MSIX\\AIUsageMeter_{version}_x64.msix" }
```

For each update it: checks the Store version (public catalog) and the git tag `v<Store version>`; counts commits after that tag touching `Win/` (the first folder of `buildCmd`); bumps `PACKAGE_VERSION` in `Build.cmd`; runs `Build.cmd`; verifies the MSIX (version, `Identity Name`, fresh file); syncs the listing text with `Description.md` and the privacy text with `PrivacyPolicy.md`; uploads through its Chrome extension in the signed-in Partner Center session; submits; then commits `Build.cmd` and pushes the annotated tag `v<version>`. Only one app is released at a time.

Consequences for this repo:

- Never edit the `set "PACKAGE_VERSION=..."` line format; bump it only through a release (or by hand for a manual one).
- Keep `Description.md` and `PrivacyPolicy.md` true to the app: update them in the same commit as a feature that changes what the app reads, sends or stores. Update `What's new in this version` before each release.
- Commits that touch only `docs/`, `Mac/`, etc. do not trigger a release; anything under `Win/` does.

### Per-app settings still needed in Store Release Manager

Its first-submission plan is written for the learning apps, so AIUsageMeter needs, in that repo: pricing **free, no trial** (`PricingRules.FreeApps`), one screenshot `MainEn.png` for the listing (`StoreAssets.MainOnlyScreenshotApps`), and category **Developer tools** instead of the hard-coded *Education / Study aids* (`SubmissionPlan.Category`). The age-rating answer "primarily a news or educational product" should be *No*. ⚠️ Not done yet: these change shared code there.

## First release checklist

1. Decide the product name ([01-overview.md](01-overview.md#product-name)); re-run `make_icons.py --name`.
2. **Human:** reserve the name in Partner Center, read *Product identity*.
3. Fill `STORE_IDENTITY.md`, copy the identity into `Package.appxmanifest`.
4. Add the project to Store Release Manager (`manual-projects.json`, regenerate `project-mapping.json`) with the Store ID, and the per-app settings above.
5. Run `Build.cmd` as administrator once and fix any WACK warnings.
6. Publish from Store Release Manager (first publish fills pricing, properties, age ratings and the listing).
