<div align="center">

# SCM JT Edition

### Special Context Menu + JT Edition

**One right-click. Everything visible.**

A Windows 11 context-menu enhancement for Explorer and Nilesoft Shell.

</div>

---

## What is SCM JT Edition?

SCM JT Edition makes the full context-menu experience available from a single right-click. It is designed to remove the extra steps normally needed to reach extended Windows context-menu commands and Shift-only Nilesoft Shell entries.

## Features

- **Skip “Show More Options”** — requests the extended/classic context-menu path directly instead of requiring a second click.
- **Nilesoft Shell integration** — temporarily simulates Left Shift during an Explorer right-click so menu entries configured to require Shift can be displayed.
- **No keyboard shortcut required** — no need to physically hold Left Shift to reveal those entries.
- **Configurable Shift automation** — turn the automatic Left Shift behavior on or off in Windhawk settings.

## Requirements

- Windows 11, 64-bit
- [Windhawk](https://windhawk.net/)
- [Nilesoft Shell](https://nilesoft.org/) for Nilesoft-specific menu entries

The Windows context-menu behavior can work without Nilesoft Shell; the Nilesoft-specific feature requires Nilesoft Shell to be installed and configured.

## Installation

1. Install [Windhawk](https://windhawk.net/).
2. Open the SCM JT Edition source file: [`special-context-menu-jt.wh.cpp`](special-context-menu-jt.wh.cpp).
3. Copy its full contents into a new Windhawk mod, or use Windhawk's local mod editor.
4. Compile and enable the mod.
5. Keep **Automatic Left Shift** enabled to reveal Shift-only Nilesoft Shell entries automatically.

## Settings

| Setting | Default | Description |
|---|---:|---|
| Automatic Left Shift | Enabled | Temporarily simulates Left Shift for Explorer right-clicks. Disable it to stop the automatic Shift behavior. |

## How it works

SCM JT Edition uses Explorer/Shell hooks to suppress the Windows 11 modern context-menu presenter and a low-level mouse hook to apply a brief synthetic Left Shift press during Explorer right-clicks. The synthetic key is released shortly after the menu-opening click, with a failsafe release timer as a safeguard.

## Compatibility notes

Some Explorer/Shell interfaces used for context-menu customization are undocumented Windows internals. Microsoft may change them in future Windows updates, so compatibility can vary by Windows build. The Explorer tree mini-menu hook is best-effort and may not be available on every build.

## Project information

- **Name:** Special Context Menu + JT Edition
- **Short name:** SCM JT Edition
- **Mod ID:** `special-context-menu-jt`
- **Version:** `1.0.0`
- **Author:** Jakaria Tanjim
- **GitHub:** [jakariatanjim-svg](https://github.com/jakariatanjim-svg)

---

<div align="center">

Made by **Jakaria Tanjim**

</div>
