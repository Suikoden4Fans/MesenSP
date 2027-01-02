Add-Type -AssemblyName System.Windows.Forms, System.Drawing, UIAutomationClient, UIAutomationTypes
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class U {
	[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
	[DllImport("user32.dll")] public static extern void mouse_event(uint f, int dx, int dy, int d, IntPtr e);
	[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
	[DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int hh, bool r);
	[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
	[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte sc, uint f, IntPtr e);
}
"@
[U]::SetProcessDPIAware() | Out-Null
New-Item -ItemType Directory -Force shots | Out-Null
$script:n = 0
function Shot($name) {
	$script:n++
	$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
	$bmp = New-Object Drawing.Bitmap $b.Width, $b.Height
	$g = [Drawing.Graphics]::FromImage($bmp)
	$g.CopyFromScreen($b.Location, [Drawing.Point]::Empty, $b.Size)
	$codec = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
	$par = New-Object Drawing.Imaging.EncoderParameters 1
	$par.Param[0] = New-Object Drawing.Imaging.EncoderParameter ([Drawing.Imaging.Encoder]::Quality), 80L
	$ms = New-Object IO.MemoryStream
	$bmp.Save($ms, $codec, $par)
	$t = [Convert]::ToBase64String($ms.ToArray())
	for($i = 0; $i -lt $t.Length; $i += 4000) { Write-Host ("@SHOT {0:D2}_{1} {2}" -f $script:n, $name, $t.Substring($i, [Math]::Min(4000, $t.Length - $i))) }
	$g.Dispose(); $bmp.Dispose()
}
function MoveTo($x, $y) { [U]::SetCursorPos($x, $y) | Out-Null; Start-Sleep -Milliseconds 80 }
function Click($x, $y) { MoveTo $x $y; [U]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 60; [U]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 300 }
function RClick($x, $y) { MoveTo $x $y; [U]::mouse_event(8, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 60; [U]::mouse_event(16, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 300 }
function Down($x, $y) { MoveTo $x $y; [U]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 60 }
function Up() { [U]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 60 }
function Key($vk, $ms = 60) { [U]::keybd_event($vk, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds $ms; [U]::keybd_event($vk, 0, 2, [IntPtr]::Zero); Start-Sleep -Milliseconds 100 }
function Keys($s) { [System.Windows.Forms.SendKeys]::SendWait($s); Start-Sleep -Milliseconds 300 }
$auto = [System.Windows.Automation.AutomationElement]
function Windows() { $auto::RootElement.FindAll([System.Windows.Automation.TreeScope]::Children, [System.Windows.Automation.Condition]::TrueCondition) | ForEach-Object { try { "$($_.Current.Name) | $($_.Current.ClassName) | $($_.Current.ProcessId) | $($_.Current.BoundingRectangle)" } catch {} } }
function Dump($pid_, $depth = 6) {
	$walker = [System.Windows.Automation.TreeWalker]::ControlViewWalker
	function Rec($e, $d) { if($d -gt $depth) { return }; try { "{0}{1} '{2}' {3}" -f ('  ' * $d), $e.Current.ControlType.ProgrammaticName, $e.Current.Name, $e.Current.BoundingRectangle } catch {}; $c = $walker.GetFirstChild($e); while($c) { Rec $c ($d + 1); $c = $walker.GetNextSibling($c) } }
	foreach($w in $auto::RootElement.FindAll([System.Windows.Automation.TreeScope]::Children, (New-Object System.Windows.Automation.PropertyCondition($auto::ProcessIdProperty, $pid_)))) { Rec $w 0 }
}
function FindName($pid_, $name) {
	$cond = New-Object System.Windows.Automation.AndCondition((New-Object System.Windows.Automation.PropertyCondition($auto::ProcessIdProperty, $pid_)), (New-Object System.Windows.Automation.PropertyCondition($auto::NameProperty, $name)))
	$auto::RootElement.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond)
}
function ClickName($pid_, $name, $index = 0) {
	$all = @(FindName $pid_ $name)
	if($all.Count -le $index) { Write-Host "NOT FOUND: $name"; return $false }
	$r = $all[$index].Current.BoundingRectangle
	Write-Host "click '$name' at $r"
	Click ([int]($r.X + $r.Width / 2)) ([int]($r.Y + $r.Height / 2))
	return $true
}
