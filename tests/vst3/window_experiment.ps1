# SPDX-License-Identifier: GPL-2.0-or-later
# Scratch experiment (not for main): open Convolver's window in the 64-bit
# VSTHost, for a module given by -Module (the x64 build directly, or the
# 32-bit build through VSTHost's bridge). It lists VSTHost's menus, chooses
# the plug-in's Edit command, waits, and keeps screenshots, every window's
# text, VSTHost's own processes and the Convolver log. Always exits 0.
param(
    [Parameter(Mandatory)][string] $Module,
    [Parameter(Mandatory)][string] $VstHost,
    [Parameter(Mandatory)][string] $Evidence
)
$ErrorActionPreference = 'Continue'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Windows.Forms, System.Drawing
$out = (New-Item -ItemType Directory -Force -Path $Evidence).FullName
$log = Join-Path $out 'Convolver.log'
$A = [System.Windows.Automation.AutomationElement]
$Tree = [System.Windows.Automation.TreeScope]
$True_ = [System.Windows.Automation.Condition]::TrueCondition

function Shot([string] $name) {
    try {
        $b = [System.Windows.Forms.SystemInformation]::VirtualScreen
        $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.CopyFromScreen($b.Left, $b.Top, 0, 0, $bmp.Size)
        $bmp.Save((Join-Path $out "$name.png"), [System.Drawing.Imaging.ImageFormat]::Png)
        Write-Output "Screenshot $name.png"
    } catch { Write-Output "No screenshot ${name}: $_" }
}
function Tree-Ids([int] $root) {
    $all = @(Get-CimInstance Win32_Process | Select-Object ProcessId, ParentProcessId, Name, ExecutablePath)
    $ids = @($root); $grew = $true
    while ($grew) {
        $grew = $false
        foreach ($e in $all) {
            if ($ids -contains $e.ParentProcessId -and $ids -notcontains $e.ProcessId) { $ids += $e.ProcessId; $grew = $true }
        }
    }
    foreach ($e in $all) { if ($ids -contains $e.ProcessId) { Write-Host "  process $($e.ProcessId) $($e.Name) $($e.ExecutablePath)" } }
    return , $ids
}
function Windows-Text([int[]] $ids) {
    foreach ($w in $A::RootElement.FindAll($Tree::Children, $True_)) {
        if ($ids -notcontains $w.Current.ProcessId) { continue }
        Write-Output "Window '$($w.Current.Name)' ($($w.Current.ClassName)) of process $($w.Current.ProcessId):"
        foreach ($e in $w.FindAll($Tree::Descendants, $True_)) {
            if ($e.Current.Name) { Write-Output "    $($e.Current.ControlType.ProgrammaticName): $($e.Current.Name)" }
        }
    }
}
function Open-Menus {
    @($A::RootElement.FindAll($Tree::Children,
        (New-Object System.Windows.Automation.PropertyCondition($A::ClassNameProperty, '#32768'))))
}
function Escape-All { 1..4 | ForEach-Object { [System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep -Milliseconds 150 } }

Write-Output "Opening $Module in $VstHost"
$p = Start-Process -FilePath $VstHost -WorkingDirectory (Split-Path $VstHost) -PassThru `
    -ArgumentList @('/noload', '/nosave', '/nolocal', ('"' + $Module + '"')) -Environment @{ CONVOLVER_LOG = $log }
$null = $p.Handle
Start-Sleep -Seconds 15
Shot 'loaded'
$main = $null
foreach ($w in $A::RootElement.FindAll($Tree::Children, $True_)) {
    if ($w.Current.ProcessId -eq $p.Id -and $w.Current.Name -like 'VSTHost*') { $main = $w }
}
if (-not $main) {
    Write-Output "VSTHost has no main window (exited: $($p.HasExited))"
} else {
    # The menu bar, each menu expanded once and listed.
    $bar = $main.FindFirst($Tree::Descendants,
        (New-Object System.Windows.Automation.PropertyCondition($A::ControlTypeProperty, [System.Windows.Automation.ControlType]::MenuBar)))
    $edit = $null
    if ($bar) {
        foreach ($item in $bar.FindAll($Tree::Children, $True_)) {
            $name = $item.Current.Name
            Write-Output "Menu '$name':"
            try { $item.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern).Expand() } catch { Write-Output "  cannot expand: $_"; continue }
            Start-Sleep -Milliseconds 400
            foreach ($menu in Open-Menus) {
                foreach ($entry in $menu.FindAll($Tree::Children, $True_)) {
                    $label = $entry.Current.Name
                    Write-Output "  '$label' enabled=$($entry.Current.IsEnabled)"
                    if (-not $edit -and $label -match '^(&)?Edit\b' -and $name -match 'Plug') { $edit = @($name, $label) }
                }
            }
            Escape-All
        }
    } else { Write-Output 'No menu bar found' }
    if ($edit) {
        Write-Output "Choosing '$($edit[1])' in menu '$($edit[0])'"
        $item = $bar.FindFirst($Tree::Children, (New-Object System.Windows.Automation.PropertyCondition($A::NameProperty, $edit[0])))
        $item.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern).Expand()
        Start-Sleep -Milliseconds 400
        foreach ($menu in Open-Menus) {
            $entry = $menu.FindFirst($Tree::Children, (New-Object System.Windows.Automation.PropertyCondition($A::NameProperty, $edit[1])))
            if ($entry) {
                try { $entry.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke() }
                catch { Write-Output "Invoke failed: $_" }
            }
        }
    } else {
        Write-Output 'No Edit command under a Plug-in menu; trying Ctrl+E on the main window'
        try { $main.SetFocus() } catch {}
        [System.Windows.Forms.SendKeys]::SendWait('^e')
    }
    Start-Sleep -Seconds 15
}
Shot 'window'
Write-Output "VSTHost has exited: $($p.HasExited)$(if ($p.HasExited) { " (exit $($p.ExitCode))" })"
Write-Output 'VSTHost and its descendants:'
$ids = Tree-Ids $p.Id
Windows-Text ([int[]] $ids)
if (Test-Path -LiteralPath $log) { Write-Output 'Convolver log:'; Get-Content -LiteralPath $log | ForEach-Object { "  $_" } }
else { Write-Output 'Convolver wrote no log.' }
$errs = Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Level = 2; StartTime = (Get-Date).AddMinutes(-3) } -ErrorAction SilentlyContinue
foreach ($e in $errs) { Write-Output "Application error event $($e.Id) $($e.ProviderName): $($e.Message)" }
if (-not $p.HasExited) { try { $p.Kill($true) } catch {} }
exit 0
