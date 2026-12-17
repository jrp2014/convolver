# SPDX-License-Identifier: GPL-2.0-or-later
# Run the just-built Win32 module in VSTHost's dedicated x86 bridge on the Windows runner.
#
# The archive comes from -Cache when a copy with the SHA-256 recorded in
# vsthost.sha256 is there. Otherwise it is downloaded and, if its SHA-256
# matches, copied into -Cache, and the step output stored=true asks the
# workflow to keep it. A failed download or a changed archive is not a defect
# in the change under test: the check then warns, naming the new SHA-256 for
# someone to verify, and is skipped. A copy that matches always runs the check,
# and any failure of Convolver in VSTHost fails the step.
param(
    [Parameter(Mandatory)][string] $Module,
    [Parameter(Mandatory)][string] $WorkDirectory,
    [Parameter(Mandatory)][string] $Cache
)
$ErrorActionPreference = 'Stop'
$modulePath = (Resolve-Path -LiteralPath $Module).Path
# Refuse an old work directory so neither an earlier log nor VSTHost preferences can pass the test.
$work = New-Item -ItemType Directory -Path $WorkDirectory
$url = 'https://www.hermannseib.com/programs/vsthostx86.zip'
# The publisher updates this URL in place. Verify a new version before changing
# the digest in vsthost.sha256; the workflow's cache key follows that file
# alone, so only a new digest starts a new cache.
$expected = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'vsthost.sha256') -TotalCount 1).Trim()
$cached = Join-Path $Cache 'vsthostx86.zip'

function Skip([string] $reason) {
    throw $reason
}

$archive = $null
if (Test-Path -LiteralPath $cached) {
    $digest = (Get-FileHash -Algorithm SHA256 -LiteralPath $cached).Hash
    if ($digest -eq $expected) {
        $archive = $cached
        Write-Output "Using the cached x86 VSTHost archive ($digest)"
    } else {
        Write-Output "The cached x86 VSTHost archive has SHA-256 $digest, not $expected; downloading it again"
    }
}
if (-not $archive) {
    $download = Join-Path $work.FullName 'vsthostx86.zip'
    curl.exe --fail --location --silent --show-error --retry 3 --max-time 90 $url --output $download
    if ($LASTEXITCODE -ne 0) {
        Skip "Could not download $url (curl exit $LASTEXITCODE) and no cached copy with SHA-256 $expected."
    }
    $digest = (Get-FileHash -Algorithm SHA256 -LiteralPath $download).Hash
    if ($digest -ne $expected) {
        Skip ("$url now has SHA-256 $digest, not $expected. Check the new VSTHost release, " +
            'then record its digest in tests/vst3/vsthost.sha256.')
    }
    New-Item -ItemType Directory -Force -Path $Cache | Out-Null
    Copy-Item -LiteralPath $download -Destination $cached -Force
    # Tells the workflow's next step to save the cache.
    if ($env:GITHUB_OUTPUT) { Add-Content -LiteralPath $env:GITHUB_OUTPUT -Value 'stored=true' }
    $archive = $download
}

Expand-Archive -LiteralPath $archive -DestinationPath $work.FullName
$exe = Get-Item -LiteralPath (Join-Path $work.FullName 'vsthost.exe')
$log = Join-Path $work.FullName 'Convolver.log'
Write-Output "VSTHost $($exe.VersionInfo.FileVersion) x86 ($digest) loading $modulePath"

$arguments = @('/noload', '/nosave', '/nolocal', ('"' + $modulePath + '"'))
$bridged = $env:PROBE_CASE -eq 'bridge'
if ($bridged) { $arguments = @('/forceBridged') + $arguments }
$process = Start-Process -FilePath $exe.FullName -WorkingDirectory $work.FullName -PassThru `
    -ArgumentList $arguments `
    -Environment @{ CONVOLVER_LOG = $log; TEMP = $work.FullName; TMP = $work.FullName }
# Reading the handle now keeps ExitCode available after the process ends.
$null = $process.Handle
try {
    $prefix = " in vsthostbridge32 \(process [0-9]+\): "
    if (-not $bridged) { $prefix = " in vsthost \(process $($process.Id)\): " }
    $started = $prefix + 'Started at [1-9][0-9]* Hz, 2 in, 2 out, blocks of up to [1-9][0-9]* frames\.'
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.Elapsed.TotalSeconds -lt 45) {
        if ($process.HasExited) { throw "VSTHost exited before stereo start (exit $($process.ExitCode))" }
        if (Test-Path -LiteralPath $log) {
            $lines = Get-Content -LiteralPath $log
            if (($lines -match ($prefix + 'Session: Convolver ')) -and ($lines -match $started)) {
                Write-Output $lines
                $bridge = $process
                if ($bridged) {
                    $bridge = Get-Process -Name VSTHostBridge32 | Where-Object {
                        $_.Path -eq (Join-Path $work.FullName 'VSTHostBridge32.exe')
                    }
                    if (@($bridge).Count -ne 1) { throw 'Could not identify the dedicated VSTHost bridge' }
                }
                python -X utf8 -u "$PSScriptRoot/vsthost_controls.py" $process.Id $work.FullName $bridge.Id
                if ($LASTEXITCODE -ne 0) { throw 'VSTHost control check failed.' }
                return
            }
        }
        Start-Sleep -Milliseconds 250
    }
    if (Test-Path $log) { Get-Content $log }
    throw 'VSTHost did not report a Convolver session and stereo start within 45 seconds.'
} finally {
    # VSTHost may exit by itself between the check and Kill().
    if (-not $process.HasExited) {
        try { $process.Kill($true) } catch [InvalidOperationException] {}
        $process.WaitForExit()
    }
    $process.Dispose()
}
