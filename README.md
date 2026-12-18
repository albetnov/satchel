# Satchel — RDR 2 Mod Manager

Satchel is a Qt Quick desktop app for managing a Red Dead Redemption 2 mod
collection on Linux (including Steam/Proton) and Windows. It detects ASI and LML
mods, lets you enable or disable them, filter the inventory, and review
associated INI and log files.

Use **Run** in the game header to start the Steam copy of RDR 2. For a
non-Steam installation, open **Run options → Non-Steam launch…** and
choose the executable. Windows launches that executable directly. Linux requires
[UMU Launcher](https://github.com/Open-Wine-Components/umu-launcher); Satchel
checks for `umu-run` before enabling the setup and uses UMU's default Proton
version and a separate prefix for that game folder. Proton version, prefix,
arguments, and working folder can be adjusted in the setup dialog. If UMU is not
found, install it through your distribution and choose **Check again**.

**Run options** can launch with the current mod states or enter Safe Mode and
launch. Safe Mode disables enabled ASI/LML mods and keeps them disabled until you
choose **Restore saved mod states**. Satchel watches for the game process to start and exit; an
exit does not by itself indicate a crash. If it finds a Windows exception exit
code, a new game-specific dump, a Proton crash report, or a possible unhandled
exception in a fresh Proton log, it opens a report prompt with the available
evidence and recommends Safe Mode for the next run. Proton log signals can come
from a helper process and do not establish the cause; Satchel does not decode
dump stack traces. Without crash evidence, Satchel only reports that the game
closed. A slow start remains watched; use
**Options → Stop waiting for RDR 2** to stop monitoring without stopping Steam.
On Linux, add
`PROTON_LOG=1 %command%` to the game's Steam launch options to enable Proton
logs. To collect Proton crash-report files too, add
`PROTON_CRASH_REPORT_DIR=/path/to/crash-reports` to those launch options; Satchel
detects the directory from the running game process and attaches new files from
that session. Proton does not clean up this directory, so manage its contents.
A fresh log can also be reviewed from the footer after the game exits.

Backups are stored in `~/.local/share/Satchel/backups/` on Linux and
`%LOCALAPPDATA%/Satchel/backups/` on Windows.

## Add a mod

From Inventory, select **Add mod** to browse for a local folder or `.zip`, `.7z`,
or `.rar` archive. Review the package tree and install target before continuing.
Files start included except `.md` and `.txt` documentation. Toggle inclusion in
the destination tree, or use its
Included and Excluded filters to change which entries are visible. Select
**View source tree** to inspect the full package and read `.md` or `.txt` files.
Existing destination files are backed up before replacement.

Packages with a FOMOD installer (`fomod/moduleconfig.xml`) are detected
automatically: choose their options in the review dialog and the configured
files install to their configured destinations. Options whose dependencies
are missing from the game folder show a warning but can still be selected. A
malformed FOMOD configuration falls back to the manual review above.

Choose **Plugin · map into other mods** as the install target. Plugin source
files are stored in Satchel's app-data `plugins` folder, not installed directly
into the game folder. During review, select one or more target mods in the
searchable target list and drag plugin files or folders from the left source
tree onto the right target destination tree to create mappings manually. Adding the plugin copies each
mapped file into every selected target; Satchel detects whether each copy
replaces an existing destination file (with a backup) or adds a new file. When
a source file is copied to more than one target or destination, the mapping and
source tile are marked **Copies** so the duplicate is explicit. Plugins and mods
modified by them carry a **PLUGIN** badge in Inventory, and target Overviews
list applied plugins under **Modified by plugins**. Open a Plugin in Inventory
to edit mappings, re-apply, or revert a target; reverting removes added files
and restores replaced ones. A plugin with applied targets cannot be deleted
until those targets are reverted, and a target mod with an applied plugin cannot
be deleted until the plugin is reverted. Updating a plugin keeps its existing
targets and mappings, preserves backups, and re-applies the updated files.

From **Discovery**, open a listing and choose a supported file version to stage
it for the same package review. In-app downloads require your own Nexus Mods
API key: paste it into the field at the top of Discovery (with a link there to
get one from Nexus) and choose **Save and check**. Satchel checks it with
Nexus, then stores it only on this device in its configuration folder;
browsing works without a key. Without one, open the file page on Nexus,
download the archive in your browser, then choose it from the Discovery
detail view. Packages remain subject to the
same file review, destination selection, and backup behavior as local imports.
Mods installed from Discovery retain their Nexus source and file version; use
**Check for updates** on the Downloads page to scan every linked mod for a
newer file version, or the **Update** button in Inventory to review one mod.

The **Downloads** page shows the sequential download queue (one download at a
time, the rest waiting), every archive downloaded through Satchel kept on this
device under the app-data `downloads` folder — review or delete them there
without downloading again — failed downloads with Retry, and the results of
the last update check.

## Install OptiScaler

Open **Dependencies**, choose Vulkan or DirectX, then fetch and install the
latest OptiScaler release. Vulkan installs OptiScaler as `OptiScaler.asi` and
places `OptiPatcher.asi` in the game's `plugins/` folder. It requires an ASI
loader at `RDR2/dinput8.dll`, such as Ultimate ASI Loader or the ScriptHook V2
mod loader; Satchel checks for this loader before installing. DirectX installs
OptiScaler as `dxgi.dll`. Existing destination files are backed up before
replacement.

## Scan for conflicts

**Conflict Scanner is experimental.** Select **Scan** to inspect the selected
game folder. Select a finding to review the resources, mods, and evidence
involved; open **Scan notes** for missing files and mappings that could not be
analyzed. The scan is read-only. Resource overlap does not establish that mods
are incompatible at runtime, and a scan with no findings does not prove
compatibility.

## Review an exception report

**Exception Reporter is experimental.** Collect supported game logs and crash
artifacts for local review. The workspace shows runtime findings; use Conflict
Scanner for static overlaps. Exported JSON includes the static scan as context.
Satchel does not upload reports. Review their information before sharing.

## Development setup

Install Qt 6.8 or newer with Qt Quick, Quick Controls, Dialogs, Network, XML,
and Concurrent, plus a C++20 compiler, CMake, Ninja, LibArchive, and the tools
in `mise.toml`.
Python 3 is also required for the C++ lint task.

```sh
mise install
mise run run
```

To build without launching:

```sh
mise run build
```

The executable is written to `bin/`.

To build an optimized release executable:

```sh
mise run build:release
```

Development and release builds share the executable in `bin/`. After a release
build, restore the development executable with
`cmake --build --preset dev --target rdr2-mod-manager --clean-first` before
using development tasks that launch it.

To build a local Linux AppImage instead:

```sh
mise run build:appimage
```

This requires ImageMagick (`convert`) for the icon. On first use it downloads
pinned linuxdeploy tools into `build/appimage-tools/` and verifies them
against the same checksums as the release workflow, then writes
`satchel-x86_64.AppImage` to the repository root. A local AppImage
bundles your host Qt and system libraries; distribution releases are built
by GitHub Actions on Ubuntu 24.04 (see Releases below).

## Common tasks

| Command | Purpose |
| --- | --- |
| `mise run run` | Build and launch Satchel. |
| `mise run build` | Build the desktop app. |
| `mise run build:release` | Build an optimized release executable. |
| `mise run build:appimage` | Build a local Linux AppImage at the repository root. |
| `mise run check` | Build, run linters and behavior checks, and check formatting. |
| `mise run test:asan` | Run backend tests with AddressSanitizer (GCC or Clang). |
| `mise run format` | Format C++ and QML sources. |

Run `mise tasks` to see all available development commands.

## Releases

GitHub Actions runs the backend tests with AddressSanitizer, and builds and
tests on Windows, on branch pushes, pull requests, and tag pushes. A passing
tag push also publishes a Linux x86-64 AppImage named
`satchel-<tag>-x86_64.AppImage` and a Windows x64 zip named
`satchel-<tag>-windows-x64.zip` (extract it anywhere and run
`rdr2-mod-manager.exe`; it is unsigned, so Windows may show a SmartScreen
warning). Release notes list commits since the nearest preceding reachable
tag, or all commits for the first tag. GitHub usernames are included when
GitHub can associate an author with an account; otherwise the commit author
name is shown.

Release jobs run only in `albetnov/satchel`, for protected tags pushed by the
repository owner. GitHub rulesets restrict tag creation, updates, and deletion,
as well as default-branch updates and deletion, to the owner. Maintain these
protections: a workflow file on an untrusted tag could otherwise change its own
release conditions. Releases are skipped if the tag is not protected.

While the repository is private, CI jobs are skipped on automatic events; use
**Actions → CI and release → Run workflow** to run them manually. They start
running automatically on pushes and pull requests once the repository is made
public.

Download the AppImage, make it executable (`chmod +x <file>.AppImage`), and run
it. The release bundles Qt and LibArchive and is built on Ubuntu 24.04; it still
requires a compatible Linux system and architecture. Qt source is provided as a
separate release asset. License information and instructions for replacing Qt
libraries are included inside the AppImage.

## License

Satchel is available under the [MIT License](LICENSE). Third-party license notices are
available in the app's About page.
