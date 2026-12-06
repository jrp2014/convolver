# SPDX-License-Identifier: GPL-2.0-or-later
# Run the just-built Win32 module in VSTHost's own process on the Windows runner.
param(
    [Parameter(Mandatory)][string] $Module,
    [Parameter(Mandatory)][string] $WorkDirectory
)
$ErrorActionPreference = 'Stop'
$modulePath = (Resolve-Path -LiteralPath $Module).Path
# Refuse an old work directory so neither an earlier log nor VSTHost preferences can pass the test.
$work = New-Item -ItemType Directory -Path $WorkDirectory
$archive = Join-Path $work.FullName 'vsthostx86.zip'
$url = 'https://www.hermannseib.com/programs/vsthostx86.zip'
curl.exe --fail --location --silent --show-error --retry 3 --max-time 90 $url --output $archive
if ($LASTEXITCODE -ne 0) { throw "Could not download x86 VSTHost from $url" }
# The publisher updates this URL in place. Verify a new version before changing the digest.
$expected = '41e9f570f8f7286114c4429721cb6741da59534ccac1c8dd184ad2213a74bb7e'
$digest = (Get-FileHash -Algorithm SHA256 -LiteralPath $archive).Hash
if ($digest -ne $expected) { throw "VSTHost archive SHA-256 changed: $digest (expected $expected)" }
Expand-Archive -LiteralPath $archive -DestinationPath $work.FullName
$exe = Get-Item -LiteralPath (Join-Path $work.FullName 'vsthost.exe')
$log = Join-Path $work.FullName 'Convolver.log'
Write-Output "VSTHost $($exe.VersionInfo.FileVersion) x86 ($digest) loading $modulePath"

$process = Start-Process -FilePath $exe.FullName -WorkingDirectory $work.FullName -PassThru `
    -ArgumentList @('/noload', '/nosave', '/nolocal', ('"' + $modulePath + '"')) `
    -Environment @{ CONVOLVER_LOG = $log }
try {
    $prefix = " in vsthost \(process $($process.Id)\): "
    $started = $prefix + 'Started at [1-9][0-9]* Hz, 2 in, 2 out, blocks of up to [1-9][0-9]* frames\.'
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.Elapsed.TotalSeconds -lt 45) {
        if ($process.HasExited) { throw "VSTHost exited before stereo start (exit $($process.ExitCode))" }
        if (Test-Path -LiteralPath $log) {
            $lines = Get-Content -LiteralPath $log
            if (($lines -match ($prefix + 'Session: Convolver ')) -and ($lines -match $started)) {
                Write-Output $lines
                return
            }
        }
        Start-Sleep -Milliseconds 250
    }
    throw 'VSTHost did not report a Convolver session and stereo start within 45 seconds.'
} finally {
    if (-not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
    $process.Dispose()
}
