<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Report a problem

[Using Convolver](README.md) · [Troubleshooting](troubleshooting.md)

For anyone using Convolver who found something wrong, or something
hard to follow. It says what to collect on macOS, Windows and Linux, and
where to send it.

**In short:**

- Open an issue on [GitHub](https://github.com/jrp2014/convolver/issues/new/choose):
  **Problem report** for a crash, wrong sound or refused filter, **Feedback**
  for what worked, what was confusing or what you missed. You
  need a free GitHub account.
- On macOS and Windows, press **Copy Diagnostics** in Convolver's window
  and paste it into the report. On Linux, where the window has no
  such button, attach the Convolver log file instead.
- On Windows, if Convolver will not install, or a host does not find or
  load it, also paste the report from
  [Convolver Doctor](#convolver-doctor).
- Say which system, host and version you used, how you loaded the filter,
  and whether the problem is in playback, an export or a reopened project.
- For a question about setting up or using Convolver, rather than
  something wrong, ask in [Q&A](https://github.com/jrp2014/convolver/discussions/categories/q-a) in the project's GitHub Discussions.

**Status:** reports from people using Convolver decide what is fixed next. The [status page](../project/status.md)
says what is ready and what has not been checked yet, and
[limits](limits.md) what Convolver does not do.

## 1. Note what happened

Write down, while you remember them:

- What you did, what you expected and what happened instead.
- How the filter was loaded: **Choose File…**, **Try an Example**, a
  recent file or **Reload** in Convolver's window, dropping a file on the
  window (macOS and Windows), the host's file chooser (LV2), a preset from
  the host's preset menu, or a reopened project.
- Where the problem shows: in what you hear while playing, in an export or
  render, or after reopening the project.
- The host and its version (for example REAPER 7.2), your system and its
  version, and the processor (for example macOS 26.1 on Apple M2, or
  Windows 11 on x64).
- The sample rate, the track's input and output channels and the buffer
  size, if you know them.

## 2. Collect Convolver's messages

Convolver explains every failure in the
[Convolver log](plugin-status.md#the-convolver-log), a text file with
one line for each load and failure. Each line of the file names the
Convolver version, so it also says which version you ran.

If **Bypass**, **Mix** or **Gain** in the VST® 3 window seems to have no effect,
keep playback running. Press **Copy Diagnostics** before changing the
control, then change it, play a new note and copy again. Paste each
report separately. If the host has its own bypass, switch Convolver's
Bypass off, try the host's bypass and copy once more.

Compare the **VST3 parameter changes** lines in the same instance.
**Last edit** gives the last value Convolver sent to the host. **OK**
means the host accepted that call. **Failed** means the call did not
succeed. In that case, the control goes back to its
previous value unless the host supplied a newer one. Try the edit again
during playback. **Received** gives the last value the
host sent to audio processing and a running count in brackets. **Last
audio** gives the target used for the last piece of audio Convolver
processed. **Window** gives the current control value. A difference can
be temporary during an edit. If it persists while playing, include both
reports. If the segment count stops advancing, the host may have
stopped calling Convolver. If it keeps advancing while Bypass says
`last edit on (OK), received none, last audio off`, the processor has
yet to receive a Bypass change. The host can also send automation or
restore settings independently of an edit.

**Gain** tracks the Manual setting in dB. In Estimated or Clip-safe
mode the plug-in keeps that setting for when you return to Manual.
Look under **Settings** for the gain the current mode uses. Gain
applies only to the filtered part of the signal.

### macOS

In Convolver's window, press **Copy Diagnostics**, on the **Technical
details** row. It copies the filter's details, the software versions
and this instance's recent log lines, with what the windows logged about
Recent Filters, as text, ready to paste.

If the window will not open, copy the whole log in Terminal instead:

```sh
pbcopy < ~/Library/Logs/Convolver/Convolver.log
```

GarageBand and other sandboxed hosts keep that file inside their own
folder, `~/Library/Containers/<host>/Data/Library/Logs/Convolver/`, which
**Show Log in Finder** in the window opens. If the window will not open there, copy
the last hour's lines from the system log instead, and give the Convolver
version in the report, since these lines do not name it:

```sh
log show --last 1h --info --predicate 'eventMessage CONTAINS "Convolver"' --style compact | pbcopy
```

### Windows

In Convolver's window, press **Copy Diagnostics**, as on macOS: it copies
the filter's details, the software versions and this instance's recent log
lines as text, the window's own (such as a file dialog that would not
open) included.

If the window will not open, or your version has none, press
**Windows+R**, type `%LOCALAPPDATA%\Convolver` and press Enter. Attach
`Convolver.log` from the folder that opens to the report, or copy it in
PowerShell:

```powershell
Get-Content "$env:LOCALAPPDATA\Convolver\Convolver.log" | Set-Clipboard
```

Also copy the plug-in's **Status** text, if your host shows it in its
generic plug-in window or parameter list.

#### Convolver Doctor

Convolver Doctor describes Convolver on a Windows computer: Windows and
its Visual C++ runtimes, the entries Convolver's installers made, every
copy of the plug-in in the folders hosts scan (which kind of host each
suits, its version and any library it lacks), which copy each kind of
host finds, and the recent sessions in the Convolver log. It lists first
what needs attention, such as two copies that the same kind of host can
find. Having the x64 and 32-bit packages installed side by side is
normal. It works even when the plug-in will not load, and it changes
nothing. It checks that the libraries the plug-in needs are present, but
not whether the Visual C++ runtime is new enough for it.

1. Open `bin\convolver-doctor.exe` in the folder Convolver was installed
   to (`C:\Program Files\Convolver`, or
   `C:\Program Files (x86)\Convolver` for the 32-bit package, unless you
   chose another). If Convolver will not install, download
   `Convolver-Doctor-<version>-windows-x86-unsigned.exe` from the
   [release page](https://github.com/jrp2014/convolver/releases) instead:
   it runs on every Windows computer. Windows may ask you to confirm
   before an unsigned program first runs.
2. Press **Copy Report** and paste the report into the problem report, or
   press **Save As…** and attach the file.

The report shows your account's folders as `%USERPROFILE%` and
`%LOCALAPPDATA%`, so it does not show your user name.

To make the report without the window, for example in a script, give
`--save FILE` to write it to a file, or `--text` to print it. The exit
code is 0 when nothing needs attention, 1 when something does, and 2
when it could not make or write the report. It is a window program, so
in Command Prompt run it with `start /wait`, which waits for it and sets
`%ERRORLEVEL%`:

```bat
start /wait "" "C:\Program Files\Convolver\bin\convolver-doctor.exe" --save report.txt
```

### Linux

Attach `~/.local/state/convolver/convolver.log` to the report (under
`$XDG_STATE_HOME` if you set it), or copy it. On Wayland:

```sh
wl-copy < ~/.local/state/convolver/convolver.log
```

On X11:

```sh
xclip -selection clipboard < ~/.local/state/convolver/convolver.log
```

Also copy the plug-in's **Status** text, if your host shows it. The LV2
plug-in has no file of its own: copy the host's log instead.

### The command-line tools

Copy the whole message the tool printed, and the command you ran. For the
version, run `./bin/convolver --version` (`.\bin\convolver --version` in
PowerShell) from the folder that holds `bin/`: the extracted package, or
where an installer put the tools (`Application Support/Convolver` under the
chosen Mac Library, or the folder you chose on Windows).

## 3. Open the issue

1. Go to [new issue](https://github.com/jrp2014/convolver/issues/new/choose)
   and choose **Problem report** or **Feedback**.
2. Fill in the form with what you noted in step 1.
3. Paste Convolver's messages into **Messages**, or drag the log file onto
   the form to attach it.
4. Add the filter if it is small: the `.cfg` file, or the IR's channels,
   length and sample rate. The bundled examples in `examples/` are best, if
   they show the problem too.

**Keep private things out.** The log and Copy Diagnostics name file paths,
which can include your user name and folder names; edit them before you
paste if you prefer. Do not attach private recordings or session files.
Keep levels low when you try unfamiliar IRs.

**Check it worked:** the issue appears in the
[list of issues](https://github.com/jrp2014/convolver/issues) with your
form's answers. jrp, the maintainer, may ask for more details there, so keep
notifications on for it. If the form will not take the log file, paste its
last lines into **Messages** instead.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
