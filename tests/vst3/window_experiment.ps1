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
    # The frame's Win32 menu, read and used through the menu handle: UI
    # Automation finds no menu bar in VSTHost's window.
    Add-Type -Namespace Exp -Name Menu -MemberDefinition @'
[DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr hWnd);
[DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr hMenu);
[DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr hMenu, int nPos);
[DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr hMenu, int nPos);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr hMenu, uint uIDItem, System.Text.StringBuilder lpString, int cchMax, uint flags);
[DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
'@
    $hwnd = [IntPtr] $main.Current.NativeWindowHandle
    $script:found = $null
    function Walk([IntPtr] $menu, [string] $path) {
        $count = [Exp.Menu]::GetMenuItemCount($menu)
        for ($i = 0; $i -lt $count; $i++) {
            $text = New-Object System.Text.StringBuilder 256
            [void][Exp.Menu]::GetMenuStringW($menu, [uint32] $i, $text, 256, 0x400)
            $label = $text.ToString()
            $sub = [Exp.Menu]::GetSubMenu($menu, $i)
            $id = [Exp.Menu]::GetMenuItemID($menu, $i)
            Write-Output "  $path > '$label' id=$id$(if ($sub -ne [IntPtr]::Zero) { ' (menu)' })"
            if ($sub -ne [IntPtr]::Zero) {
                Walk $sub "$path > $label"
            } elseif (-not $script:found -and ($path -replace '&', '') -match 'PlugIn > Window' -and $label -match '^&?Edit') {
                $script:found = @($id, "$path > $label")
            }
        }
    }
    [void][Exp.Menu]::SetForegroundWindow($hwnd)
    Start-Sleep -Milliseconds 500
    $bar = [Exp.Menu]::GetMenu($hwnd)
    Write-Output "VSTHost's menu ($bar):"
    if ($bar -ne [IntPtr]::Zero) { Walk $bar '' }
    if ($script:found) {
        Write-Output "Choosing $($script:found[1]) (WM_COMMAND $($script:found[0]))"
        [void][Exp.Menu]::PostMessageW($hwnd, 0x0111, [IntPtr] [int] $script:found[0], [IntPtr]::Zero)
    } else {
        Write-Output 'No Edit command under a Plug-in menu'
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
foreach ($e in $errs | Where-Object ProviderName -ne 'Microsoft-Windows-Security-SPP') { Write-Output "Application error event $($e.Id) $($e.ProviderName): $($e.Message)" }
if (-not $p.HasExited) { try { $p.Kill($true) } catch {} }
exit 0
