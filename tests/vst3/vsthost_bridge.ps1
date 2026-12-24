# SPDX-License-Identifier: GPL-2.0-or-later
# Evidence, not a test (REL-56): what the 64-bit VSTHost does with the 32-bit
# Convolver, which it can only run through its own bridge program. A user's
# 64-bit VSTHost raised a long run of exceptions on a computer with both
# Windows packages installed, and listed the 32-bit copy too. This opens the
# 32-bit module in the 64-bit VSTHost and keeps what can be seen after
# -Seconds: a screenshot, the text of every window VSTHost's processes show,
# the processes it started and the Convolver log. It always exits 0.
param(
    [Parameter(Mandatory)][string] $Module,
    [Parameter(Mandatory)][string] $Cache,
    [Parameter(Mandatory)][string] $Evidence,
    [int] $Seconds = 30
)
$ErrorActionPreference = 'Continue'
$modulePath = (Resolve-Path -LiteralPath $Module).Path
$out = New-Item -ItemType Directory -Force -Path $Evidence
$expected = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'vsthost-x64.sha256') -TotalCount 1).Trim()
$archive = Join-Path $Cache 'vsthostx64.zip'
if (-not (Test-Path -LiteralPath $archive)) {
    New-Item -ItemType Directory -Force -Path $Cache | Out-Null
    curl.exe --fail --location --silent --show-error --retry 3 --max-time 90 `
        https://www.hermannseib.com/programs/vsthostx64.zip --output $archive
}
if (-not (Test-Path -LiteralPath $archive) -or (Get-FileHash -Algorithm SHA256 -LiteralPath $archive).Hash -ne $expected) {
    Write-Output "::warning title=VSTHost bridge evidence skipped::no 64-bit VSTHost archive with SHA-256 $expected"
    exit 0
}
$work = Join-Path $out.FullName 'vsthost'
Expand-Archive -LiteralPath $archive -DestinationPath $work -Force
Write-Output 'The 64-bit VSTHost archive holds:'
Get-ChildItem -LiteralPath $work -Recurse -Name | ForEach-Object { "  $_" }
$exe = Get-ChildItem -LiteralPath $work -Recurse -Filter 'vsthost.exe' | Select-Object -First 1
$log = Join-Path $out.FullName 'Convolver.log'
Write-Output "Opening $modulePath in $($exe.FullName) ($($exe.VersionInfo.FileVersion))"
$process = Start-Process -FilePath $exe.FullName -WorkingDirectory $exe.DirectoryName -PassThru `
    -ArgumentList @('/noload', '/nosave', '/nolocal', ('"' + $modulePath + '"')) `
    -Environment @{ CONVOLVER_LOG = $log }
$null = $process.Handle
Start-Sleep -Seconds $Seconds
# VSTHost's own descendants (its bridge, if it starts one), found through
# their parent process ids; nothing else on the machine is listed or stopped.
$all = @(Get-CimInstance Win32_Process | Select-Object ProcessId, ParentProcessId)
$tree = @($process.Id)
$found = $true
while ($found) {
    $found = $false
    foreach ($entry in $all) {
        if ($tree -contains $entry.ParentProcessId -and $tree -notcontains $entry.ProcessId) {
            $tree += $entry.ProcessId
            $found = $true
        }
    }
}
$started = @($tree | Select-Object -Skip 1 | ForEach-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue })
Write-Output "VSTHost has exited: $($process.HasExited)$(if ($process.HasExited) { " (exit $($process.ExitCode))" })"
Write-Output "Processes VSTHost started (its bridge would be one):"
foreach ($p in $started) {
    $path = try { $p.Path } catch { '' }
    Write-Output "  $($p.ProcessName) (process $($p.Id)) $path, window: $($p.MainWindowTitle)"
}

# The screen as it is now, dialogs included.
try {
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $bounds = [System.Windows.Forms.SystemInformation]::VirtualScreen
    $bitmap = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.CopyFromScreen($bounds.Left, $bounds.Top, 0, 0, $bitmap.Size)
    $bitmap.Save((Join-Path $out.FullName 'screen.png'), [System.Drawing.Imaging.ImageFormat]::Png)
    Write-Output "Screenshot: $(Join-Path $out.FullName 'screen.png')"
} catch {
    Write-Output "No screenshot: $_"
}

# Every top-level window of those processes, with all the text UI
# Automation finds in it (a message box's text is a child element).
try {
    Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
    $ids = @($process.Id) + @($started | ForEach-Object Id)
    $root = [System.Windows.Automation.AutomationElement]::RootElement
    $windows = $root.FindAll([System.Windows.Automation.TreeScope]::Children,
        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($window in $windows) {
        if ($ids -notcontains $window.Current.ProcessId) { continue }
        Write-Output "Window '$($window.Current.Name)' of process $($window.Current.ProcessId):"
        $all = $window.FindAll([System.Windows.Automation.TreeScope]::Descendants,
            [System.Windows.Automation.Condition]::TrueCondition)
        foreach ($element in $all) {
            if ($element.Current.Name) { Write-Output "    $($element.Current.ControlType.ProgrammaticName): $($element.Current.Name)" }
        }
    }
} catch {
    Write-Output "No window text: $_"
}

if (Test-Path -LiteralPath $log) {
    Write-Output 'Convolver log:'
    Get-Content -LiteralPath $log | ForEach-Object { "  $_" }
} else {
    Write-Output 'Convolver wrote no log.'
}
foreach ($p in @($process) + $started) {
    if (-not $p.HasExited) { try { $p.Kill($true) } catch {} }
}
exit 0
