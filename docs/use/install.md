<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Install the plug-ins

[Using Convolver](README.md)

[Download Convolver](https://github.com/jrp2014/convolver/releases/latest)
and follow the steps for [macOS](#macos), [Windows](#windows) or
[Linux](#linux). Then [add Convolver to a track](add-to-a-track.md)
and [play the echo](first-sound-in-a-host.md).

Every package includes VST® 3, the command-line tools, examples and guides.
For a ZIP archive or your own build, see [copy a plug-in by hand](#copy-a-plug-in-by-hand).
Already installed? [Replace or remove a copy](#replace-or-remove).

**Status:** the installers have not yet been tried by a person on a clean
computer; the [status page](../project/status.md) says what has.

<a id="installers"></a>

## macOS

Requires macOS 15 or later. The installer includes the Audio Unit and VST3.

1. Download the installer for your Mac's processor from the release page:
   the file ending `macos-arm64.pkg` for Apple silicon, `macos-x86_64.pkg`
   for Intel (`…-unsigned.pkg` for an unsigned download), and
   [check the download](#check-the-download). **Apple menu > About This Mac**
   shows **Chip** (such as Apple
   M1) on Apple silicon and **Processor** on Intel.
2. Open it. A signed and notarized installer opens normally; the release
   notes say whether yours is. For an unsigned one, see
   [unsigned downloads](#unsigned-downloads).
3. In **Destination Select**, choose **Install for me only** for your home
   folder's `~/Library` or **Install for all users of this computer** for
   `/Library`. If Convolver is already installed, a warning when the
   installer opens lists the versions in both places and gives the rule
   each choice follows (see [older copies](#older-copies-on-macos)).

   The picture shows the destination choices in the 1.4.53 installer.

   <img src="images/mac-installer-destination.jpg" alt="The Convolver 1.4.53 installer on macOS at Destination Select, in the dark appearance, asking How do you want to install this software? with Install for me only selected under Install for all users of this computer, and the note You have chosen to install this software in your home folder. Only the current user will be able to use this software." width="500">

4. Keep the selected items: both plug-ins, the tools, and **Move older
   copies in your account to the Trash**. **Customize** shows the version
   and destination of each item and lets you leave items out. Installing
   or updating either plug-in also installs the shared **Try an Example**
   filters, even if you leave out the command-line tools.
5. Open your host and let it rescan its plug-ins.

Inside the selected Library the VST3 goes in `Audio/Plug-Ins/VST3`, the
Audio Unit in `Audio/Plug-Ins/Components`, and the tools, examples and
guides in `Application Support/Convolver`
([where the examples are](first-sound-in-a-host.md#where-the-examples-are)).

**If GarageBand, Logic or another Audio Unit host does not list
Convolver** after a rescan, macOS's cached list of Audio Units may be out
of date. Refresh it and check the unit with Apple's validator:

```sh
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aufx Conv CONV
```

The unit appears as **Convolver: Convolver** among effects. Logic and
GarageBand run the same check when they first see it.

### Older copies on macOS

Hosts look in your own account's plug-in folder before the all-users one
and use the first Convolver they find there, so an older copy in your own
folder would hide a new installation for all users. The installer deals
with that:

| You have | You choose | What happens to your copies |
| --- | --- | --- |
| Copies in your own Library | All users | Each plug-in of yours that is no newer than the all-users one goes to your Trash, named with its version (`Convolver 0.22.27.vst3`); drag it back to use it again. If macOS does not let the installer use your Trash, it goes to `Library/Audio/Plug-Ins/Convolver older copies` in your home folder instead, where hosts do not look. Then, if none of your plug-ins is left, the all-users tools are installed and your own are no newer, your own tools are removed by their uninstaller, leaving any files you added; tools whose installation record is missing stay, because their version is unknown. A newer copy of yours stays, and hosts keep using it; so does one whose version cannot be read, and one reached through a linked folder. |
| Copies for all users | Only for me | They stay, for other accounts; hosts on your account may still find them. The installer's notice gives the command to remove them: `sudo sh "/Library/Application Support/Convolver/uninstall.sh"`. |
| Copies in the place you choose | That place | They are updated, unless one is newer than the installer's. |

Before you choose, the installer lists the copies it found and their
versions. A bundle named `Convolver.vst3` or `Convolver.component` with
another identifier is marked "not Convolver": it belongs to another
product, nothing moves it, and installing in its Library would write over
it, so move it elsewhere first. One whose identifier cannot be read is
marked "identity unknown", and nothing moves it either.

The installer tidies only the account that started it, and moves nothing in
other accounts' folders; an installation from the command line or a
management tool that does not name that account tidies none. Its log
(**Window > Installer Log**) lists each step under "Convolver".

## Windows

On Windows 11, choose the package for your host, usually x64.

1. Install the [Microsoft Visual C++ v14 Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist) (also
   called the 2015–2022 runtime), `vc_redist.x64.exe`, if your computer
   does not have it; the 32-bit package needs `vc_redist.x86.exe`. The
   installer stops and says so if it is missing (a silent installation
   ends with exit code 1). The plug-in has its own FFT code and needs no
   other library.
2. Download the file ending `windows-x86_64-unsigned-setup.exe` from the
   release page, or `windows-x86-unsigned-setup.exe` for a
   [32-bit host](#32-bit-windows-hosts).
3. [Check the download](#check-the-download), then open it. If Windows
   says "Windows protected your PC", follow the steps for
   [unsigned downloads](#unsigned-downloads).
4. Choose the folder for the tools, examples and guides. Windows installs
   the plug-in separately, in the shared VST3 folder for your host.
5. Open your host and add **Convolver** as a VST3 effect. See the
   [steps for your host](add-to-a-track.md#in-some-common-hosts) to rescan
   or select the plug-in file in VSTHost.

### Where the Windows installer puts the files

| Package and system | Shared folder the host scans | Default folder for tools, examples and guides |
| --- | --- | --- |
| x64 host on 64-bit Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Convolver` |
| x86 (32-bit) host on 64-bit Windows | `C:\Program Files (x86)\Common Files\VST3` | `C:\Program Files (x86)\Convolver` |
| x86 host on 32-bit Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Convolver` |

In the shared folder, `Convolver.vst3` is a folder that contains the
plug-in and its resources. The 32-bit plug-in file inside it is
`Contents\x86-win\Convolver.vst3`. The x64 file is
`Contents\x86_64-win\Convolver.vst3`. Keep the whole folder together.
If you used the [2006 Convolver](#from-the-2006-windows-convolver),
`convolverVST.dll` belongs to that earlier version.

The folder you chose at installation contains the following files.

- `bin\` holds three command-line programs. Run `convolver.exe` to filter
  audio files, `convolver-preset.exe` to make presets, or
  `convolver-equalizer-apo.exe` to export an Equalizer APO configuration.
  It also holds Convolver Doctor, `convolver-doctor.exe`, a window that
  describes the Convolver installations and plug-in copies on the computer
  for a [problem report](report-a-problem.md#convolver-doctor).
- `examples\` holds filters, presets and audio to try in the host. Start
  with [your first sound](first-sound-in-a-host.md).
- `docs\use\` holds the user guides. `licenses\` holds the licence notices.

### Upgrading on Windows

Before it changes anything, the installer checks that Windows will let it
remove the previous version's files and the plug-in bundle. If a plug-in
host or another program has one of them open, the installer stops with a
message naming the file or folder, and the previous version stays installed and
works: close your plug-in hosts, or restart Windows, and run the
installer again (a silent installation ends with exit code 1). It also
stops, in the same way, when Windows does not let it examine one of those
files or folders, and when a drive has no room for the new files: it asks
for all of their size, as if the previous version freed nothing.

These checks cannot foresee everything: a program that opens one of the
files in the seconds after the check, a virus scanner that blocks a new
file, or a power cut part-way can still leave no working Convolver. Run the
installer again once the cause is gone: it installs the new version whole.

The installer then removes the previous version's files. It replaces a
Convolver bundle copied by hand into the shared VST3 folder as a whole.
If the `Convolver.vst3` there is another
product's, cannot be identified, or also holds the plug-in for the other
kind of Windows host (32-bit or 64-bit), the installer leaves it alone
and stops before changing anything, naming the bundle (a silent
installation ends with exit code 1): move it out of that folder and run
the installer again. What an upgrade interrupted by an open host leaves
behind is still replaced. If Windows keeps the previous version's
uninstaller in use for a moment after removing that version, as it does
for the x64 installer on Windows on Arm, the installer waits up to 10
seconds, then moves it aside as `Uninstall-previous.exe` for Windows to
delete at the next restart. If Windows will not let it be
moved either, setup stops before installing anything and asks you to
restart Windows and run it again; the previous version is already removed
by then.

Hosts look in your own account's plug-in folder before the all-users one.
If your account's VST3 folder
(`%LOCALAPPDATA%\Programs\Common\VST3`) holds a Convolver for the same
processor type that is no newer, the installer shows a page that moves it,
ticked, to `%LOCALAPPDATA%\Convolver\Older copies` (beside the Convolver
log), where hosts do not look; delete it there once you no longer need it,
or untick the item to keep the copy where it is. If that copy is newer,
its version cannot be read, it also holds the plug-in for the other kind
of Windows host (32-bit or 64-bit), or you kept it, the installer says at
the end that hosts will keep using it. A Convolver there with no plug-in for
this kind of Windows host, such as the other package's copied by hand,
also stays, and the installer says at the end that these hosts may not
find the version just installed: delete it, and install the other
package for the hosts it served. A copy reached through a junction or
link (the folder itself, `Convolver.vst3`, or a folder above them) stays
where it is, since it may be the copy just installed; unless it is, the
installer says at the end that hosts may keep using it. The installer runs as an administrator, so if you sign in
with another account's password to install, it looks in that account's
folder, not yours.

### From the 2006 Windows Convolver

The Windows Convolver of 2005 and 2006 is a different program with
different files: a VST 2 plug-in, `convolverVST.dll`, a DirectShow filter,
`ConvolverFilter.ax`, and a Windows Media Player plug-in, `convolverWMP.dll`.
This Convolver's plug-in is a VST3 plug-in, `Convolver.vst3`, and its
installer neither replaces nor removes those files. So after installing:

- Rescan in your host and insert **Convolver** from its VST3 plug-ins. A
  host that also scans the folder holding `convolverVST.dll` may list the
  old plug-in too; that one is still the 2006 version.
- Projects that use the old plug-in keep using it, since the two have
  different identities ([identities](plugins.md#identities)). To move a
  project over, insert the new Convolver and choose the same `.cfg` file,
  or a preset made from it.
- Remove the old files once nothing uses them. For system-wide filtering,
  which the DirectShow and Media Player front ends gave, use the
  [Equalizer APO export](equalizer-apo.md).

### 32-bit Windows hosts

The Windows downloads also include a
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
- For a manual installation, copy the whole `VST3\Convolver.vst3` folder
  from the ZIP to the x86 host's shared folder in the
  [Windows locations table](#where-the-windows-installer-puts-the-files).
  Windows lists the installed package as
  **Convolver (32-bit)**, apart from the x64 installation, so both can be
  installed at once; each installer upgrades and removes only its own, and
  refuses the other's tools folder.
- It gives the same output as the x64 plug-in within float rounding but
  uses more processor time, because 32-bit code cannot use the x64 build's
  faster processing code: in one test on Linux, 8 to 26% more for room
  correction and crossovers, still under 1% and 2% of one core
  ([measurements](../develop/fft-backends.md#32-bit-x86)). Loading a long
  filter takes longer too: on GitHub's Windows test machines a 30-second stereo filter
  held a 32-bit host for 48 to 80 ms, up to two and a half times as long as
  the x64 plug-in
  ([load timing](../develop/load-timing.md#32-bit-windows)).
- A 32-bit host has at most 4 GB of memory for itself and all its
  plug-ins, so very long or many-channel filters may fail to load there
  when they would load in a 64-bit host.
- In [32-bit VSTHost](plugin-hosts.md#vsthost), use 1.58 for Convolver's
  Bypass and Mix controls. See the [versions tested](../project/host-compatibility.md#windows-hosts).

## Linux

Linux has ZIP archives only, for systems with glibc 2.35 or later
(Ubuntu 22.04 or later) and a 64-bit host. On Debian, Ubuntu and
Raspberry Pi OS, run `dpkg --print-architecture` to see which to take:

| It prints | Take the file ending |
| --- | --- |
| `amd64` | `linux-x86_64.zip` (Intel or AMD) |
| `arm64` | `linux-aarch64.zip` (64-bit Arm) |
| `armhf` or anything else | Neither: there is no package for that system |

Do not go by `uname -m` alone. It names the kernel, and a 32-bit system,
such as 32-bit Raspberry Pi OS, can run on a 64-bit kernel. On other
distributions, if `getconf LONG_BIT` prints `64`, take the file whose name
ends with what `uname -m` prints, `x86_64` or `aarch64`; otherwise there is
no package for that system. If your host is a program for the other
processor, take the host's file.

[Check the download](#check-the-download).
If you are upgrading, close the host and [remove the previous
bundles](#replace-or-remove) first so old files cannot remain inside them.

Extract the archive to a new folder and copy the bundles for your account.
In the first command, use the name of the file you downloaded: replace
`VERSION` with its version and, for 64-bit Arm, `x86_64` with `aarch64`.

```sh
unzip Convolver-VERSION-linux-x86_64.zip -d Convolver
cd Convolver
mkdir -p ~/.vst3 ~/.lv2
cp -R VST3/Convolver.vst3 ~/.vst3/
cp -R LV2/convolver.lv2 ~/.lv2/
```

Open your host and let it rescan. `lv2ls` (in Debian's
and Ubuntu's `lilv-utils`) lists the LV2 plug-ins a host will see;
Convolver appears once per channel layout
([LV2 layouts](plugin-lv2.md#lv2-channel-layouts)). To filter one program or
the whole desktop, [set up a PipeWire output](pipewire.md).

The VST3 plug-in's [window](plugin-window.md#on-linux) needs Qt 6 (6.2 or
later) or GTK 4 (4.6 or later) on the computer; the package holds neither.
Most GNOME desktops have GTK 4 already, and KDE Plasma 6 has Qt 6. On
Debian or Ubuntu, either of these installs one:

```sh
sudo apt install libqt6widgets6
sudo apt install libgtk-4-1
```

Without either, the plug-in still loads, plays and saves. The first
plug-in window you open says that Convolver's window cannot be shown, and
after that you set the plug-in with the host's own controls
([on Linux](first-sound-in-a-host.md#on-linux)).

<a id="where-each-plug-in-goes"></a>

## Copy a plug-in by hand

Close the host. Copy the complete bundle and keep the tools, examples
and guides together in a separate folder. Choose one location per plug-in.
Then reopen the host and [rescan](add-to-a-track.md) if necessary
([standard VST3 locations](https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical%2BDocumentation/Locations%2BFormat/Plugin%2BLocations.html)).

### macOS

| Bundle | Your account | All accounts |
| --- | --- | --- |
| `Convolver.vst3` | `~/Library/Audio/Plug-Ins/VST3/` | `/Library/Audio/Plug-Ins/VST3/` |
| `Convolver.component` | `~/Library/Audio/Plug-Ins/Components/` | `/Library/Audio/Plug-Ins/Components/` |

For an [unsigned ZIP](#unsigned-downloads), clear the quarantine on the
copied bundles. After copying the Audio Unit, refresh the list of units
with the two commands under [macOS](#macos).

To use **Try an Example** with either plug-in from the ZIP,
copy the archive's `examples/try` folder once to
`~/Library/Application Support/Convolver/examples/try` for your account,
or `/Library/Application Support/Convolver/examples/try` for all accounts.
Use the same Library as the plug-in. Create the parent folders if needed.
If the plug-in finds no lists, **Try an Example** is dimmed and shows
the folder it checked. After copying the files, reopen **Choose Filter**.
You can still choose your own filters.

### Windows

Copy the whole `Convolver.vst3` folder, including the examples, to
`%LOCALAPPDATA%\Programs\Common\VST3\` for your account or to the
[shared folder for your host](#where-the-windows-installer-puts-the-files)
for all accounts (administrator required).

### Linux

| Bundle | Your account | All accounts |
| --- | --- | --- |
| `Convolver.vst3` | `~/.vst3/` | `/usr/lib/vst3/` |
| `convolver.lv2` | `~/.lv2/` | `/usr/lib/lv2/` |

For the LV2 plug-in from your own build, you can instead add the build
folder to the host's search path, for example by starting the host with
`LV2_PATH="$HOME/src/convolver/build/lv2:$HOME/.lv2:/usr/local/lib/lv2:/usr/lib/lv2"`.

<a id="what-a-preview-package-contains"></a>

## What a package contains

`VST3/Convolver.vst3`, on macOS the Audio Unit `Components/Convolver.component`,
on Linux the LV2 bundle `LV2/convolver.lv2`, the tools in `bin/` (`convolver`, `convolver-preset`
and `convolver-equalizer-apo`, and on Windows Convolver Doctor, `convolver-doctor.exe`), example filters and their presets in `examples/`, with the first-use
examples and presets made from them in `examples/first-use/`, the filters
that [Try an Example](first-sound-in-a-host.md#where-the-examples-are)
plays, a listening
clip to play through Convolver in `examples/host-audio/`, the files of the
[null test](null-test.md) in `examples/null-test/`, these pages in
`docs/use/` (start with `docs/use/README.md`) and licence notices in
`licenses/`. [Licences](#licences) says which licence covers each program.

### Check the download

Compare the package's SHA-256 checksum with the one on the release page
before installing. Replace `FILE` with the path to the download.

| System | Command |
| --- | --- |
| macOS | `shasum -a 256 FILE` |
| Windows (PowerShell) | `Get-FileHash FILE` |
| Linux | `sha256sum FILE` |

All 64 characters must match, ignoring case. If they differ, stop and
download the package again.

## Licences

Convolver's own source code is free software under the GNU General Public
License, version 2 or (at your option) any later version (GPL-2.0-or-later).
Most of the programs in a package are distributed under version 3 or later
instead, because they are built with code under the Apache License 2.0, which
is compatible with version 3 of the GPL but not version 2:

| Program | Distributed under | Why |
| --- | --- | --- |
| The command-line tools in `bin/` (`convolver`, `convolver-preset` and `convolver-equalizer-apo`), on every system | GPL-3.0-or-later | Built with libsndfile, which reads and writes their sound files. libsndfile is under the GNU Lesser General Public License 2.1 or later, and includes Apple's ALAC (Apple Lossless) code under Apache-2.0 |
| The VST3 plug-in on Windows and Linux | GPL-3.0-or-later | Built with libsndfile, as the tools are |
| The LV2 plug-in (Linux) | GPL-3.0-or-later | Built with libsndfile, as the tools are |
| The Linux window's programs inside the VST3 bundle, `convolver-window-qt6` and `convolver-window-gtk4` | GPL-2.0-or-later | Read no sound files, and contain neither. Each uses the Qt 6 or GTK 4 already on the computer, which the package does not hold |
| The Audio Unit (macOS) | GPL-3.0-or-later | Built with Apple's AudioUnitSDK, which is under Apache-2.0 |
| The VST3 plug-in on macOS | GPL-2.0-or-later | Reads sound files with macOS's own AudioToolbox, so it contains neither |
| Convolver Doctor, `bin\convolver-doctor.exe` (Windows) | GPL-2.0-or-later | Reads no sound files, and contains neither |

Neither version limits running Convolver, for any purpose. The difference
matters only if you pass the programs on to someone else. Then give them the `licenses/` folder with the programs, and offer the
corresponding source, which the release page links; each release's source
bundle holds Convolver's code and the exact libraries the packages were built
from. A copy of Convolver you change and build yourself must be passed on
under GPL-3.0-or-later too if it is built with libsndfile, and needs
[its own identities](../develop/plugin-identities.md#if-you-distribute-a-modified-build)
if you pass on a changed plug-in.

`licenses/` holds:

- `Convolver.txt`: version 2 of the GPL, which covers Convolver's source code.
- `GPL-3.0.txt`: version 3 of the GPL.
- `Convolver-libsndfile.txt`: which programs contain libsndfile, Apple's
  attribution for the ALAC code, and why those programs are GPL-3.0-or-later.
- `libsndfile.txt` and `Apache-2.0.txt`: libsndfile's licence and the Apache
  License 2.0 that covers its ALAC code; `upstream/` holds libsndfile's own
  author and licence files.
- `vst3sdk.txt`: the VST 3 SDK's MIT licence. Each plug-in's own credits, in
  `Convolver.vst3/Contents/Resources/NOTICE.txt`, say which licence covers it.
- The licences of the other code built in: the FFT code on Windows and Linux
  (`PFFFT.txt`), Ooura's FFT on every platform (`Ooura.txt`: the FFT code
  on Windows and Linux, and the Response analysis in the plug-ins and
  command line everywhere), the LV2 headers on Linux (`lv2.txt`), and on
  macOS the Audio Unit's notice and AudioUnitSDK's licence
  (`Convolver-AU.txt` and `audiounitsdk.txt`, also inside the component in
  `Contents/Resources/licenses/`).
- `DEPENDENCIES.json`: each library's release, source address and licence.

<a id="unsigned-previews"></a>

## Unsigned downloads

If the release notes identify your download as unsigned,
[check the download](#check-the-download) before opening it.

### macOS

- **Installer (`.pkg`):** the first time you open it, macOS says it cannot verify the
  installer or its developer; close that message (**Done** or **OK**). Open
  **System Settings**, then **Privacy & Security**, scroll down to the message
  that the installer was blocked and choose **Open Anyway**. macOS asks once
  more (**Open** or **Open Anyway**) and then for your password or Touch ID,
  and the installer starts. **Open Anyway** is offered for about an hour after
  the first attempt.
- **ZIP archive:** the bundle carries only an ad-hoc signature. Files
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

### Windows

If the installer shows "Windows protected your PC", choose **More info**.
An unsigned installer shows "Unknown publisher". Choose **Run anyway**
only if you have verified the file name and checksum. You can also [copy the bundle from the ZIP](#copy-a-plug-in-by-hand).

### Linux

After verifying the archive, [copy the bundles](#copy-a-plug-in-by-hand).

## Replace or remove

Close the host before replacing or removing a bundle, and keep backups of your
projects. To replace a copied bundle, delete the old one first and then copy
the new one, so no files from the old version stay inside it. Look in both
locations for [your system](#where-each-plug-in-goes). Keep one copy.
Hosts use your own account's copy first, even when it is older.
Uninstallers leave other plug-ins, projects and your own presets alone.
For a manual installation, delete only the bundle you copied and the
extracted package folder.

### macOS

To list every copy, run

```sh
find ~/Library/Audio/Plug-Ins /Library/Audio/Plug-Ins -maxdepth 2 -name 'Convolver.*'
```

To remove a per-user installation with the tools, close your host and run
`sh "$HOME/Library/Application Support/Convolver/uninstall.sh"`. For an
all-users installation run `sudo sh "/Library/Application Support/Convolver/uninstall.sh"`.
The script removes the shipped files in its own Library and leaves your
own presets and files.

If you installed just a Mac plug-in, remove its bundle from the matching
Library. Once neither plug-in nor the tools remain in that Library, you
can remove the shared filters with
`sh "$HOME/Library/Application Support/Convolver/uninstall-examples.sh"`
for your account or
`sudo sh "/Library/Application Support/Convolver/uninstall-examples.sh"`
for all users. For a manual ZIP installation, remove the `examples/try`
folder you copied, keeping any files you added.

### Windows

Remove Convolver (or **Convolver (32-bit)**) in **Settings > Apps >
Installed apps**. If a file is in use, close the program using it and
run the uninstaller again.

### Linux

Close the host. For each plug-in you installed in your account, run its
removal command.

| Plug-in | Remove the bundle from your account |
| --- | --- |
| VST3 | `rm -r -- ~/.vst3/Convolver.vst3` |
| LV2 | `rm -r -- ~/.lv2/convolver.lv2` |

For a manual installation for all users, the corresponding bundles are
`/usr/lib/vst3/Convolver.vst3` and `/usr/lib/lv2/convolver.lv2`.
Remove any custom search path you added for this build.

## Check it worked

The host lists Convolver among its effects. If it does not, read the host's
scan log and see [troubleshooting](troubleshooting.md#the-host-does-not-list-convolver).

To build the plug-ins yourself, see [build from source](../develop/build.md#plug-ins).

**Next:** [your first sound in a host](first-sound-in-a-host.md).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
