# ADR 0004: Distribute the Windows app as a full MSIX through the Microsoft Store

- **Status:** Accepted
- **Date:** 2026-11-28
- **Supersedes:** the "exe + Inno Setup/WiX installer + sparse MSIX" packaging plan in [06-platforms.md](../06-platforms.md)

## Context

The plan was a plain exe with a small installer, plus a sparse MSIX only to get package identity for the Widgets Board. The developer already publishes other Win32 apps (JProject, the PMI apps) to the Microsoft Store as full MSIX packages, and releases them almost automatically with Store Release Manager (build → upload → submit → git tag). An installer would need code signing, an update mechanism and its own release steps.

## Decision

- The Windows app ships as a **full MSIX** (`runFullTrust`, x64, unsigned; the Store signs it) published to the **Microsoft Store**, built by `Win/MSIX/Build.cmd` in the layout Store Release Manager expects. Details: [08-store-release.md](../08-store-release.md).
- The plain `aum.exe` keeps working unpackaged (development, `--status`); code that behaves differently when packaged checks `win::isPackaged()`.
- Start with Windows uses the manifest `StartupTask` when packaged. This adds C++/WinRT headers and `windowsapp.lib` (Windows SDK, no new third-party dependency) (a few tens of KB in the exe).
- No separate installer and no sparse package for now.

## Consequences

- Updates, signing and installation come from the Store; releases follow the Store Release Manager pipeline and are tagged `v<version>`.
- MSIX file-system virtualization applies to `%APPDATA%` writes; see the ⚠️ items in 08-store-release.md.
- The Widgets Board (M2.5) gets package identity from the Store package.
- A Store-free download (zip of `aum.exe`) stays possible later without changes to the code.
