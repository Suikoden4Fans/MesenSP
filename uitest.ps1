. ./lib.ps1
Set-DisplayResolution -Width 1920 -Height 1080 -Force | Out-Null
Expand-Archive programs.zip roms
$exe = (Get-ChildItem app -Recurse -Filter "Super Mesen Plus.exe").FullName
$dir = Split-Path $exe
"{}" | Out-File -Encoding ascii (Join-Path $dir settings.json)
function Start-Game($rom) {
	if($rom) { $script:p = Start-Process $exe -ArgumentList $rom -PassThru } else { $script:p = Start-Process $exe -PassThru }
	$script:h = $script:p.Handle
	Start-Sleep 6
	$script:p.Refresh()
	if($script:p.HasExited) {
		Write-Host "!!!! $rom : stopped, code $('{0:X}' -f $script:p.ExitCode)"
		Start-Sleep 3
		Get-WinEvent -LogName Application -MaxEvents 3 | Where-Object { $_.Message -match "Mesen" } | Select-Object -First 1 | ForEach-Object { Write-Host $_.Message }
		return
	}
	[U]::MoveWindow($script:p.MainWindowHandle, 20, 20, 560, 860, $true) | Out-Null
	Start-Sleep 1
}
function MoveWin($name, $x, $y, $w, $hh) {
	foreach($e in $auto::RootElement.FindAll([System.Windows.Automation.TreeScope]::Children, (New-Object System.Windows.Automation.PropertyCondition($auto::ProcessIdProperty, $p.Id)))) {
		if($e.Current.Name -like $name) { [U]::MoveWindow([IntPtr]$e.Current.NativeWindowHandle, $x, $y, $w, $hh, $true) | Out-Null; Write-Host "moved $($e.Current.Name)"; Start-Sleep 1 }
	}
}
'{"Preferences":{"ShowFps":true}}' | Out-File -Encoding ascii (Join-Path $dir settings.json)
function Check-Alive($what) { $p.Refresh(); Write-Host "$what : exited $($p.HasExited)" }
function Menu($name, $wait = 3) { [U]::SetForegroundWindow($p.MainWindowHandle) | Out-Null; Start-Sleep -Milliseconds 300; ClickMain "Debug"; ClickName $p.Id $name | Out-Null; Start-Sleep $wait }
function ClickMain($name) {
	#The menu of the main window: other windows also have a "Debug" menu
	foreach($e in @(FindName $p.Id $name)) {
		$r = $e.Current.BoundingRectangle
		if($r.X -lt 580 -and $r.Y -lt 80 -and $r.Y -gt 40) { Click ([int]($r.X + $r.Width / 2)) ([int]($r.Y + $r.Height / 2)); return }
	}
	Write-Host "NOT FOUND in the main window: $name"
}

Add-Type @"
using System;
using System.Runtime.InteropServices;
public class L {
	[DllImport("user32.dll")] static extern IntPtr SendMessageTimeout(IntPtr h, uint m, IntPtr w, IntPtr l, uint f, uint t, out IntPtr r);
	public static string Latency(IntPtr h) {
		var s = new System.Diagnostics.Stopwatch(); double max = 0, sum = 0; IntPtr r; int n = 40;
		for(int i = 0; i < n; i++) { s.Restart(); SendMessageTimeout(h, 0, IntPtr.Zero, IntPtr.Zero, 0, 5000, out r); double t = s.Elapsed.TotalMilliseconds; sum += t; max = Math.Max(max, t); System.Threading.Thread.Sleep(37); }
		return string.Format("answer of the window: average {0:0.0} ms, longest {1:0} ms", sum / n, max);
	}
}
"@
$TS = [System.Windows.Automation.TreeScope]
$CT = [System.Windows.Automation.ControlType]
function Load($what) {
	$p.Refresh(); $c = $p.TotalProcessorTime.TotalMilliseconds; $s = [Diagnostics.Stopwatch]::StartNew()
	$l = [L]::Latency($p.MainWindowHandle)
	$p.Refresh(); $cpu = ($p.TotalProcessorTime.TotalMilliseconds - $c) / $s.Elapsed.TotalMilliseconds * 100
	Write-Host ("LOAD {0}: processor {1:0} % of one core, memory {2:0} MB, {3}" -f $what, $cpu, ($p.WorkingSet64 / 1MB), $l)
}
function Win($name) {
	foreach($e in $auto::RootElement.FindAll($TS::Children, (New-Object System.Windows.Automation.PropertyCondition($auto::ProcessIdProperty, $p.Id)))) { if($e.Current.Name -like $name) { return $e } }
	Write-Host "NO WINDOW: $name"
}
function Center($e) { $r = $e.Current.BoundingRectangle; Click ([int]($r.X + $r.Width / 2)) ([int]($r.Y + $r.Height / 2)) }
#Only the controls in the right part of the window: the list has millions of rows
function Controls($type) {
	$w = Win "Memory Search"
	$c = New-Object System.Windows.Automation.PropertyCondition($auto::ControlTypeProperty, $type)
	@($w.FindAll($TS::Descendants, $c) | Sort-Object { $_.Current.BoundingRectangle.Y } | Where-Object { $_.Current.BoundingRectangle.X -gt 1150 })
}
function Pick($index, $item) {
	Center (@(Controls $CT::ComboBox)[$index]); Start-Sleep -Milliseconds 500
	$i = @(FindName $p.Id $item) | Where-Object { $_.Current.ControlType -eq $CT::ListItem } | Select-Object -First 1
	if($i) { Center $i } else { Write-Host "NOT FOUND: $item"; Keys "{ESC}" }
	Start-Sleep -Milliseconds 500
}
function Radio($name) { $e = @(FindName $p.Id $name) | Select-Object -First 1; if($e) { $r = $e.Current.BoundingRectangle; Click ([int]($r.X + 8)) ([int]($r.Y + $r.Height / 2)) } else { Write-Host "NOT FOUND: $name" } }
function Box($index) { @(Controls $CT::Edit)[$index] }
function BoxText($index) { try { (Box $index).GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value } catch { "?" } }
function TypeIn($index, $text) { Center (Box $index); Keys "^a"; foreach($c in $text.ToCharArray()) { Keys ([string]$c) }; Start-Sleep 1; Write-Host "typed $text : the box shows '$(BoxText $index)'"; NoError }
function NoError() {
	foreach($e in $auto::RootElement.FindAll($TS::Children, (New-Object System.Windows.Automation.PropertyCondition($auto::ProcessIdProperty, $p.Id)))) {
		if($e.Current.Name -eq "Super Mesen Plus") {
			$r = $e.Current.BoundingRectangle
			if($r.Width -lt 800 -and $r.Width -gt 100) { Write-Host "ERROR WINDOW at $r"; Shot error; Keys "{ENTER}"; Start-Sleep 1 }
		}
	}
}
function Apply() { ClickName $p.Id "Apply filter" | Out-Null; Start-Sleep 1 }

function ClickStart($name) {
	foreach($e in $auto::RootElement.FindAll($TS::Descendants, (New-Object System.Windows.Automation.AndCondition((New-Object System.Windows.Automation.PropertyCondition($auto::ProcessIdProperty, $p.Id)), (New-Object System.Windows.Automation.PropertyCondition($auto::ControlTypeProperty, $CT::MenuItem)))))) {
		if($e.Current.Name -like "$name*") { Write-Host "click '$($e.Current.Name)'"; Center $e; return }
	}
	Write-Host "NOT FOUND: $name..."
}
Expand-Archive arcade.zip arcade
$folder = (Resolve-Path arcade).Path
function Section($t) { Write-Host ""; Write-Host "################ $t" }
function Report($what) {
	Check-Alive $what
	if($p.HasExited) {
		Write-Host ("exit code: {0:X8}" -f $p.ExitCode)
		Get-WinEvent -LogName Application -MaxEvents 6 | Where-Object { $_.Message -match "Mesen" } | Select-Object -First 1 | ForEach-Object { Write-Host $_.Message }
	}
}
function Stop() { if(!$p.HasExited) { $p.Kill() }; Start-Sleep 1 }
function ClickTab($name) {
	$e = @(FindName $p.Id $name) | Where-Object { $_.Current.BoundingRectangle.Width -gt 0 } | Sort-Object { $_.Current.BoundingRectangle.Y } | Where-Object { $_.Current.BoundingRectangle.Y -gt 90 } | Select-Object -First 1
	if($e) { Write-Host "tab '$name' at $($e.Current.BoundingRectangle)"; Center $e } else { Write-Host "NOT FOUND: tab $name" }
}
function Hold($vk) { [U]::keybd_event($vk, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 300 }
function Release($vk) { [U]::keybd_event($vk, 0, 2, [IntPtr]::Zero); Start-Sleep -Milliseconds 300 }
function DebugKeys($name) {
	Shot "${name}_start"
	Keys "{F11}"; Start-Sleep 1; Keys "{F11}"; Start-Sleep 1; Shot "${name}_into"
	Keys "{F10}"; Start-Sleep 1; Shot "${name}_over"
	Keys "{F7}"; Start-Sleep 1; Shot "${name}_line"
	Keys "{F8}"; Start-Sleep 1; Shot "${name}_frame"
}
Write-Host (Get-Item $exe).VersionInfo.FileVersion

Section "1. Games"
foreach($f in @("neo\nam1975.zip", "neo\mslug.zip", "irr\irrmaze.zip", "irr\vliner.zip", "versions\mslug.zip", "cps\sf2.zip")) { Start-Game "`"$folder\$f`""; Start-Sleep 2; Shot $f.Replace(".", "_").Replace("\", "_"); Load $f; Report $f; Stop }

Section "2. Messages: no BIOS, the BIOS itself, incomplete BIOS"
foreach($f in @("alone\mslug.zip", "neo\neogeo.zip", "incomplete\mslug.zip")) { Start-Game "`"$folder\$f`""; Start-Sleep 2; Shot $f.Replace(".", "_").Replace("\", "_"); Report $f; Stop }

Section "3. Settings"
Start-Game "`"$folder\neo\nam1975.zip`""
ClickMain "Settings"; Start-Sleep 1
ClickName $p.Id "Arcade" | Out-Null
Start-Sleep 3
Shot settings_general
ClickTab "Input"; Start-Sleep 1; Shot settings_input
ClickTab "Video"; Start-Sleep 1; Shot settings_video
Keys "{ESC}"; Start-Sleep 1
ClickMain "Game"; Start-Sleep 1; Shot game_menu; Keys "{ESC}"; Keys "{ESC}"
Click 300 400
Keys "+{F1}"; Start-Sleep 1; Shot state_saved
Keys "{F1}"; Start-Sleep 1; Shot state_loaded
Hold 0x35; Hold 0x31; Hold 0x26; Hold 0x41; Shot keys_held; foreach($k in 0x35, 0x31, 0x26, 0x41) { Release $k }
Report "settings"
Stop

Section "4. Memory viewer"
Start-Game "`"$folder\neo\nam1975.zip`""
Menu "Memory Viewer" 4
MoveWin "Memory Viewer*" 590 10 1320 700
Click 900 300
Keys "^g"; Start-Sleep 1
Keys "10F000{ENTER}"; Start-Sleep 2
Shot memory
Load "memory viewer"
Menu "Memory Search" 4
MoveWin "Memory Search*" 590 10 1300 900
Start-Sleep 2
Shot search
Report "memory"
Stop

Section "5. Debugger of the 68000"
Start-Game "`"$folder\debugger\nam1975.zip`""
Menu "Debugger" 7; MoveWin "*ebugger*" 590 10 1320 1030; Click 900 300
Start-Sleep 1
DebugKeys "n68"
Keys "+{F10}"; Start-Sleep 2; Shot n68_back
Keys "{F5}"; Start-Sleep 1
Load "debugger open"
Report "debugger"
Stop

Section "6. Debugger of the Z80"
Start-Game "`"$folder\debugger\nam1975.zip`""
Menu "Z80 Debugger" 7; MoveWin "*ebugger*" 590 10 1320 1030; Click 900 300
Start-Sleep 1
DebugKeys "nz"
Keys "{F5}"; Start-Sleep 1
Load "Z80 debugger open"
Report "z80"
Stop
Get-ChildItem $dir -Recurse -ErrorAction SilentlyContinue | Where-Object { !$_.PSIsContainer } | ForEach-Object { Write-Host "file: $($_.FullName.Substring($dir.Length)) $($_.Length)" }
Get-WinEvent -FilterHashtable @{LogName='Application'; Level=2} -MaxEvents 5 -ErrorAction SilentlyContinue | ForEach-Object { Write-Host $_.Message }
