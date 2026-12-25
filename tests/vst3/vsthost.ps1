# SPDX-License-Identifier: GPL-2.0-or-later
# Run the just-built module in VSTHost's own process on the Windows runner:
# the Win32 module in the 32-bit VSTHost (-Architecture x86), or the x64
# module in the 64-bit VSTHost (-Architecture x64, HOST-27).
#
# The archive comes from -Cache when a copy with the SHA-256 recorded in
# vsthost.sha256 (x86) or vsthost-x64.sha256 (x64) is there. Otherwise it is
# downloaded and, if its SHA-256 matches, copied into -Cache, and the step
# output stored=true asks the workflow to keep it. A failed download or a changed archive is not a defect
# in the change under test: the check then warns, naming the new SHA-256 for
# someone to verify, and is skipped. A copy that matches always runs the check,
# and any failure of Convolver in VSTHost fails the step.
param(
    [Parameter(Mandatory)][string] $Module,
    [Parameter(Mandatory)][string] $WorkDirectory,
    [Parameter(Mandatory)][string] $Cache,
    [ValidateSet('x86', 'x64')][string] $Architecture = 'x86',
    [string] $ExpectedVersion
)
$ErrorActionPreference = 'Stop'
$modulePath = (Resolve-Path -LiteralPath $Module).Path
# Refuse an old work directory so neither an earlier log nor VSTHost preferences can pass the test.
$work = New-Item -ItemType Directory -Path $WorkDirectory
$name = "vsthost$Architecture.zip"
$url = "https://www.hermannseib.com/programs/$name"
# The publisher updates this URL in place. Verify a new version before changing
# the digest in its file; the workflow's cache key follows that file alone,
# so only a new digest starts a new cache.
$digestFile = if ($Architecture -eq 'x86') { 'vsthost.sha256' } else { "vsthost-$Architecture.sha256" }
$expected = (Get-Content -LiteralPath (Join-Path $PSScriptRoot $digestFile) -TotalCount 1).Trim()
$cached = Join-Path $Cache $name

function Skip([string] $reason) {
    Write-Output "::warning title=$Architecture VSTHost check skipped::$reason"
    if ($env:GITHUB_STEP_SUMMARY) {
        Add-Content -LiteralPath $env:GITHUB_STEP_SUMMARY -Value "Skipped $Architecture VSTHost for $modulePath. $reason"
    }
    exit 0
}

$archive = $null
if (Test-Path -LiteralPath $cached) {
    $digest = (Get-FileHash -Algorithm SHA256 -LiteralPath $cached).Hash
    if ($digest -eq $expected) {
        $archive = $cached
        Write-Output "Using the cached $Architecture VSTHost archive ($digest)"
    } else {
        Write-Output "The cached $Architecture VSTHost archive has SHA-256 $digest, not $expected; downloading it again"
    }
}
if (-not $archive) {
    $download = Join-Path $work.FullName $name
    curl.exe --fail --location --silent --show-error --retry 3 --max-time 90 $url --output $download
    if ($LASTEXITCODE -ne 0) {
        Skip "Could not download $url (curl exit $LASTEXITCODE) and no cached copy with SHA-256 $expected."
    }
    $digest = (Get-FileHash -Algorithm SHA256 -LiteralPath $download).Hash
    if ($digest -ne $expected) {
        Skip ("$url now has SHA-256 $digest, not $expected. Check the new VSTHost release, " +
            "then record its digest in tests/vst3/$digestFile.")
    }
    New-Item -ItemType Directory -Force -Path $Cache | Out-Null
    Copy-Item -LiteralPath $download -Destination $cached -Force
    # Tells the workflow's next step to save the cache.
    if ($env:GITHUB_OUTPUT) { Add-Content -LiteralPath $env:GITHUB_OUTPUT -Value 'stored=true' }
    $archive = $download
}

Expand-Archive -LiteralPath $archive -DestinationPath $work.FullName
$exe = Get-ChildItem -LiteralPath $work.FullName -Recurse -Filter 'vsthost.exe' | Select-Object -First 1
if (-not $exe) {
    $listed = (Get-ChildItem -LiteralPath $work.FullName -Recurse -Name) -join ', '
    throw "$name has no vsthost.exe; it holds: $listed"
}
$log = Join-Path $work.FullName 'Convolver.log'
Write-Output "VSTHost $($exe.VersionInfo.FileVersion) $Architecture ($digest) loading $modulePath"

# TEST-12: the visible top-level windows of a process, each as its class and
# title, for the message when VSTHost does not start Convolver.
# It never throws: a failure here must not hide the check's own message.
function Get-ProcessWindows([int] $processId) {
    try {
        if (-not ('ConvolverWindows' -as [type])) { Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class ConvolverWindows {
    delegate bool EnumProc(IntPtr window, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc proc, IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr window, StringBuilder name, int size);
    public static string[] Of(uint wanted) {
        var found = new List<string>();
        EnumWindows((window, data) => {
            uint owner;
            GetWindowThreadProcessId(window, out owner);
            if (owner == wanted && IsWindowVisible(window)) {
                var title = new StringBuilder(512);
                var name = new StringBuilder(256);
                GetWindowText(window, title, title.Capacity);
                GetClassName(window, name, name.Capacity);
                found.Add(name + " '" + title + "'");
            }
            return true;
        }, IntPtr.Zero);
        return found.ToArray();
    }
}
'@ }
        $windows = [ConvolverWindows]::Of([uint32] $processId)
    } catch {
        return "not listed ($($_.Exception.Message))"
    }
    if ($windows.Count -eq 0) { return 'none visible' }
    return $windows -join '; '
}

$process = Start-Process -FilePath $exe.FullName -WorkingDirectory $exe.DirectoryName -PassThru `
    -ArgumentList @('/noload', '/nosave', '/nolocal', ('"' + $modulePath + '"')) `
    -Environment @{ CONVOLVER_LOG = $log }
# Reading the handle now keeps ExitCode available after the process ends.
$null = $process.Handle
try {
    $prefix = " in vsthost \(process $($process.Id)\): "
    # REL-56: a host can find a different copy, or bridge one of the other
    # architecture. Match the session and stereo start to this native process.
    $session = $prefix + 'Session: Convolver '
    if ($ExpectedVersion) {
        $build = if ($Architecture -eq 'x86') { '32-bit x86' } else { '64-bit x86' }
        $session += [regex]::Escape("$ExpectedVersion ($build),") + '.*' +
            [regex]::Escape(", loaded from $modulePath.") + '$'
    }
    $started = $prefix + 'Started at [1-9][0-9]* Hz, 2 in, 2 out, blocks of up to [1-9][0-9]* frames\.'
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.Elapsed.TotalSeconds -lt 45) {
        if ($process.HasExited) { throw "VSTHost exited before stereo start (exit $($process.ExitCode))" }
        if (Test-Path -LiteralPath $log) {
            $lines = Get-Content -LiteralPath $log
            if (($lines -match $session) -and ($lines -match $started)) {
                Write-Output $lines
                return
            }
        }
        Start-Sleep -Milliseconds 250
    }
    $process.Refresh()
    # TEST-12: once (v1.4.71's tag run) VSTHost wrote no Convolver log in 45
    # seconds. Every window it shows, a dialog that holds it up included,
    # and whether the log exists, say where it stopped.
    $seen = try {
        if (Test-Path -LiteralPath $log) { 'the log holds ' + @(Get-Content -LiteralPath $log).Count + ' lines' } else { 'no log was written' }
    } catch {
        "the log could not be read ($($_.Exception.Message))"
    }
    throw ("VSTHost $Architecture (PID $($process.Id), window '$($process.MainWindowTitle)') did not report " +
        "a matching Convolver $ExpectedVersion session and stereo start for $modulePath within 45 seconds; " +
        "$seen. Its windows: $(Get-ProcessWindows $process.Id)")
} finally {
    # VSTHost may exit by itself between the check and Kill().
    if (-not $process.HasExited) {
        try { $process.Kill($true) } catch [InvalidOperationException] {}
        $process.WaitForExit()
    }
    $process.Dispose()
}
