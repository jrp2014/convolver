<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Install the plug-ins

[Using Convolver](README.md)

For anyone putting a Convolver plug-in where a host can find it, from a preview
package or from your own build. Afterwards, follow
[your first sound in a host](first-sound-in-a-host.md).

**In short:**

- Copy the whole plug-in bundle (a folder, not just the file inside it) into a
  folder your host scans, then ask the host to rescan.
- Preview packages contain the VST® 3 plug-in on macOS, Windows and Linux,
  the Audio Unit on macOS and the LV2 plug-in on Linux.
- On Windows, take the x64 package (`windows-x86_64`) unless your host is
  a 32-bit program; the `windows-x86` package is for
  [32-bit hosts](#32-bit-windows-hosts).
- For Mac packages identified as signed and notarized in the release notes,
  open the installer normally or copy the bundles from the ZIP. For unsigned
  Mac previews, allow the installer once in
  **Privacy & Security**, or, from the ZIP archive, clear the download
  quarantine for the Convolver bundles only; on Windows, an installer shows a
  SmartScreen warning.

## What a preview package contains

`VST3/Convolver.vst3`, on macOS the Audio Unit `Components/Convolver.component`,
on Linux the LV2 bundle `LV2/convolver.lv2`, the tools in `bin/` (`convolver`, `convolver-preset`
and `convolver-equalizer-apo`), example filters and their presets in `presets/`, the first-use
examples with presets made from them in `examples/first-use/`, these pages in
`docs/use/` (start with `docs/use/README.md`) and licence notices in `licenses/`. Check the package's
SHA-256 checksum against the one published with it before going further:
`shasum -a 256 FILE` on macOS, `sha256sum FILE` on Linux, or
`Get-FileHash FILE` in PowerShell on Windows. The 64-character checksum it
prints must equal the published one (case does not matter); if it does not,
download the package again.

The Audio Unit is licensed as a whole under GPL-3.0-or-later, because it is
built with Apple's AudioUnitSDK (Apache-2.0); everything else is
GPL-2.0-or-later ([Audio Unit licence](plugins.md#audio-unit-licence)).

Windows needs the [Microsoft Visual C++ v14 Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist)
(also called the 2015–2022 runtime):
`vc_redist.x64.exe`, or `vc_redist.x86.exe` for the
[32-bit package](#32-bit-windows-hosts). The installer stops and says so
if it is missing. The plug-in has
its own FFT code and needs no other library.

## Where each plug-in goes

Close the host first. Copy the complete bundle; keep the tools, examples and
these pages together in a separate folder.

| Plug-in | System | Folder for your account | For all accounts |
| --- | --- | --- | --- |
| VST3 (`Convolver.vst3`) | Windows | `%LOCALAPPDATA%\Programs\Common\VST3\` | `%COMMONPROGRAMFILES%\VST3\` (administrator) |
| VST3 | macOS | `~/Library/Audio/Plug-Ins/VST3/` | `/Library/Audio/Plug-Ins/VST3/` |
| VST3 | Linux | `~/.vst3/` | `/usr/lib/vst3/` |
| Audio Unit (`Convolver.component`) | macOS | `~/Library/Audio/Plug-Ins/Components/` | `/Library/Audio/Plug-Ins/Components/` |
| LV2 (`convolver.lv2`) | Linux | `~/.lv2/` | `/usr/lib/lv2/` |

Then reopen the host, turn on scanning for that format if needed, and use its
rescan command. Exact menu names depend on the host. Steinberg lists every
standard [VST3 location](https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical%2BDocumentation/Locations%2BFormat/Plugin%2BLocations.html).

**Audio Unit:** macOS caches its list of units. After copying, refresh it and
check the unit with Apple's validator:

```sh
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aufx Conv CONV
```

The unit appears as **Convolver: Convolver** among effects. Logic and
GarageBand run the same check when they first see it.

**LV2:** from the unpacked Linux package, copy the bundle for your account:

```sh
mkdir -p ~/.lv2
cp -R LV2/convolver.lv2 ~/.lv2/
```

Replace any older `convolver.lv2` there rather than keeping both. With your
own build, you can instead add the build folder to the host's search path,
for example by starting the host with
`LV2_PATH="$HOME/src/convolver/build/lv2:$HOME/.lv2:/usr/local/lib/lv2:/usr/lib/lv2"`.
`lv2ls` (in Debian's and Ubuntu's `lilv-utils`) lists what the host will
see; Convolver appears once per channel layout
([LV2 layouts](plugins.md#lv2-channel-layouts)). To filter everything the
computer plays, continue with [PipeWire](pipewire.md).

## 32-bit Windows hosts

From 0.22.41, the Windows downloads also include a
32-bit package, `Convolver-VERSION-windows-x86.zip`, and its installer,
`Convolver-VERSION-windows-x86-unsigned-setup.exe`. Use it only with a host
that is itself a 32-bit program: a 64-bit host cannot load it, and a 32-bit
host cannot load the x64 package. Task Manager shows "(32 bit)" after the
name of a 32-bit program.

- It holds the same VST3 plug-in, tools, examples and guides as the x64
  package, built from the same source. The plug-in has the same identity,
  so projects and presets made with one open with the other.
- It needs the Microsoft Visual C++ 2015–2022 **x86** runtime
  (`vc_redist.x86.exe` from [Microsoft](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist)), even on a computer that already has
  the x64 one.
- Copy `VST3\Convolver.vst3` from the ZIP to
  `%CommonProgramFiles(x86)%\VST3\` (`C:\Program Files (x86)\Common Files\VST3`),
  where 32-bit hosts look. The installer puts it there and the tools in
  `C:\Program Files (x86)\Convolver`. Windows lists it as
  **Convolver (32-bit)**, apart from the x64 installation, so both can be
  installed at once; each installer upgrades and removes only its own, and
  refuses the other's tools folder.
- It gives the same output as the x64 plug-in within float rounding but
  uses more processor time, because 32-bit code cannot use the x64 build's
  faster processing code: in one test on Linux, 8 to 26% more for room
  correction and crossovers, still under 1% and 2% of one core
  ([measurements](../develop/fft-backends.md#32-bit-x86)). Loading a long
  filter takes longer too: on Windows CI machines a 30-second stereo filter
  held a 32-bit host for 48 to 80 ms, up to two and a half times as long as
  the x64 plug-in
  ([load timing](../develop/load-timing.md#32-bit-windows-perf-59)).
- A 32-bit host has at most 4 GB of memory for itself and all its
  plug-ins, so very long or many-channel filters may fail to load there
  when they would load in a 64-bit host.
- It has been checked only automatically, on Windows CI machines, so far.

## Unsigned previews

Use these steps when the release notes identify your download as unsigned.

- **macOS installer (`.pkg`):** check the file's SHA-256 against the release
  notes first. The first time you open it, macOS says it cannot verify the
  installer or its developer; close that message (**Done** or **OK**). Open
  **System Settings**, then **Privacy & Security**, scroll down to the message
  that the installer was blocked and choose **Open Anyway**. macOS asks once
  more (**Open** or **Open Anyway**) and then for your password or Touch ID,
  and the installer starts. **Open Anyway** is offered for about an hour after
  the first attempt.
- **macOS ZIP archive:** the bundle carries only an ad-hoc signature. Files
  downloaded with a browser are quarantined, and hosts may refuse to load a
  quarantined unsigned bundle. After copying, clear the quarantine for this
  bundle only:

  ```sh
  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Convolver.vst3
  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Convolver.component
  ```

  Do the same for the tools if you use them (`xattr -dr com.apple.quarantine bin`
  in the package folder). This changes nothing else; do not turn off Gatekeeper
  for the whole system.
- **Windows:** an unsigned installer shows "Windows protected your PC". Choose
  **More info**, check that the publisher is "Unknown publisher" and that the
  file name matches, then **Run anyway**. Copying the bundle from the ZIP
  shows no warning.

## Installers

Preview installers are also made for macOS and Windows; Linux has the ZIP
archive only. They have not yet been tried by a person on a clean computer. The Windows installer puts the plug-in in the
all-users VST3 folder and the tools in the Convolver folder you choose;
upgrading removes the previous version's files first, and a bundle copied
there by hand is replaced whole.

Hosts look in your own account's plug-in folder before the all-users one
and use the first Convolver they find there, so an older copy in your own
folder would hide a new installation for all users. The installers deal
with that for you:

- **Windows:** if your account's VST3 folder
  (`%LOCALAPPDATA%\Programs\Common\VST3`) holds a Convolver for the same
  processor type that is no newer, the installer shows a page that moves it,
  ticked, to `%LOCALAPPDATA%\Convolver\Older copies` (beside the Convolver
  log), where hosts do not look; delete it there once you no longer need it,
  or untick the item to keep the copy where it is. If that copy is newer,
  its version cannot be read, it also holds the plug-in for the other kind
  of Windows host (32-bit or 64-bit), or you kept it, the installer says at
  the end that hosts will keep using it. The installer runs as an administrator, so if you sign in
  with another account's password to install, it looks in that account's
  folder, not yours.
- **macOS:** see below.

On macOS, choose the installer for your Mac's processor: `macos-arm64`
for Apple silicon, `macos-x86_64` for Intel. **Apple menu > About This
Mac** shows **Chip** (such as Apple M1) on Apple silicon and **Processor**
on Intel. In **Destination
Select**, choose **Install for me only** for your home folder's `~/Library`
or **Install for all users of this computer** for `/Library`. Before you
choose, the installer lists the Convolver versions already in both places
and gives the rule each choice follows; afterwards, its log says what moved
and what stayed. The 0.22.27
installer offered only the all-users location.

Both plug-ins, the tools and **Move older copies in your account to the
Trash** are selected by default. **Customize** shows the version and
destination of each item and lets you leave items out. Inside the selected
Library the VST3 goes in `Audio/Plug-Ins/VST3`, the Audio Unit in
`Audio/Plug-Ins/Components`, and the tools, examples and guides in
`Application Support/Convolver`
([where the examples are](first-sound-in-a-host.md#where-the-examples-are)).

| You have | You choose | What happens to your copies |
| --- | --- | --- |
| Copies in your own Library | All users | Each plug-in of yours that is no newer than the all-users one goes to your Trash, named with its version (`Convolver 0.22.27.vst3`); drag it back to use it again. If macOS does not let the installer use your Trash, it goes to `Library/Audio/Plug-Ins/Convolver older copies` in your home folder instead, where hosts do not look. Then, if none of your plug-ins is left, the all-users tools are installed and your own are no newer, your own tools are removed by their uninstaller, leaving any files you added; tools whose installation record is missing stay, because their version is unknown. A newer copy of yours stays, and hosts keep using it; so does one whose version cannot be read, and one reached through a linked folder. |
| Copies for all users | Only for me | They stay, for other accounts; hosts on your account may still find them. The installer gives the command to remove them: `sudo sh "/Library/Application Support/Convolver/uninstall.sh"`. |
| Copies in the place you choose | That place | They are updated, unless one is newer than the installer's. |

The installer tidies only the account that started it, and moves nothing in
other accounts' folders; an installation from the command line or a
management tool that does not name that account tidies none. Its log
(**Window > Installer Log**) lists each step under "Convolver".

To remove a per-user installation with the tools, close your host and run
`sh "$HOME/Library/Application Support/Convolver/uninstall.sh"`. For an
all-users installation run `sudo sh "/Library/Application Support/Convolver/uninstall.sh"`.
The script removes the shipped files in its own Library and leaves your
own presets and files. If you installed just a plug-in, remove its bundle
from the matching Library.
After installing, refresh the Audio Unit list as above.

## Replace or remove

Close the host before replacing or removing a bundle, and keep backups of your
projects. To replace a copied bundle, delete the old one first and then copy
the new one, so no files from the old version stay inside it. Look in both
folders of [the table above](#where-each-plug-in-goes) and keep one copy:
hosts use the one in your own account's folder first, even when it is
older. On macOS, this lists every copy:

```sh
find ~/Library/Audio/Plug-Ins /Library/Audio/Plug-Ins -maxdepth 2 -name 'Convolver.*'
```

To remove a copied installation, delete only the bundle you copied
and the extracted package folder. Uninstallers leave other plug-ins, projects
and your own presets alone; on Windows, a file in use stops the uninstaller,
which you can then run again.

## Check it worked

The host lists Convolver among its effects. If it does not, read the host's
scan log and see [troubleshooting](troubleshooting.md#the-host-does-not-list-convolver).

To build the plug-ins yourself, see [build from source](../develop/build.md#plug-ins).

**Next:** [your first sound in a host](first-sound-in-a-host.md).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
