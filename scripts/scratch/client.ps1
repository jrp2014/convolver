# SPDX-License-Identifier: GPL-2.0-or-later
# Scratch: a UI Automation client in another process, reading the window as a screen reader does.
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$ae = [System.Windows.Automation.AutomationElement]
$all = [System.Windows.Automation.Condition]::TrueCondition
$title = New-Object System.Windows.Automation.PropertyCondition($ae::NameProperty, 'Convolver test host')
$until = (Get-Date).AddMinutes(20)
$reads = 0
while ((Get-Date) -lt $until) {
    foreach ($window in $ae::RootElement.FindAll('Children', $title)) {
        try {
            foreach ($e in $window.FindAll('Descendants', $all)) {
                $null = $e.Current.Name, $e.Current.LocalizedControlType
                foreach ($p in $e.GetSupportedPatterns()) { $null = $e.GetCurrentPattern($p) }
                $v = $null
                if ($e.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$v)) {
                    $null = $v.Current.Value
                    $reads++
                    if ($reads % 200 -eq 1) { [Console]::Out.WriteLine("client: $reads values, now '$($v.Current.Value)'") }
                }
            }
        } catch { $null = $_ }
    }
    [GC]::Collect()
}
