# Opens the app on Windows and takes pictures of it, to see how it really looks there.
# Usage: windows_pictures.ps1 <folder of the app> <folder for the pictures>
param([string]$App, [string]$Out)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Native {
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr window);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect area);
  public struct Rect { public int Left, Top, Right, Bottom; }
}
"@
[Native]::SetProcessDPIAware() | Out-Null
New-Item -ItemType Directory -Force $Out | Out-Null

function Shot($Name) {
  $area = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $picture = New-Object System.Drawing.Bitmap $area.Width, $area.Height
  $pen = [System.Drawing.Graphics]::FromImage($picture)
  $pen.CopyFromScreen($area.Location, [System.Drawing.Point]::Empty, $area.Size)
  $picture.Save((Join-Path $Out "$Name.png"))
  $pen.Dispose()
}
function Press($Keys, $Wait = 900) {
  [System.Windows.Forms.SendKeys]::SendWait($Keys)
  Start-Sleep -Milliseconds $Wait
}

$notes = Join-Path $env:TEMP "mandua-pictures"
New-Item -ItemType Directory -Force "$notes\projects" | Out-Null
Set-Content -Encoding utf8 "$notes\projects\Road map.md" "# Road map`n`nSome *text* with a [[Other]] link.`n`n- [ ] Pay rent`n- [x] Done`n"
Set-Content -Encoding utf8 "$notes\Other.md" "# Other`n"
$program = Start-Process -PassThru (Join-Path $App "mandua-gui.exe") "`"$notes`""
for ($i = 0; $i -lt 60 -and $program.MainWindowHandle -eq 0; $i++) {
  Start-Sleep -Milliseconds 500
  $program.Refresh()
}
if ($program.MainWindowHandle -eq 0) { throw "The app does not open" }
Start-Sleep 3
[Native]::SetForegroundWindow($program.MainWindowHandle) | Out-Null
$screen = [System.Windows.Forms.Screen]::PrimaryScreen
$area = New-Object Native+Rect
[Native]::GetWindowRect($program.MainWindowHandle, [ref]$area) | Out-Null
"screen $($screen.Bounds.Width)x$($screen.Bounds.Height), window $($area.Left),$($area.Top) to $($area.Right),$($area.Bottom)"
Shot "1-home"
Press "{F10}"; Press "{DOWN}"; Shot "2-menu"
Press "{RIGHT}"; Press "{RIGHT}"; Press "{RIGHT}"; Shot "3-menu-view"
Press "{ESC}"; Press "{ESC}"
Press "^," 2000; Shot "4-settings"
Press "{ESC}"
Press "^f"; Press "^e" 1500; Shot "5-note"
Stop-Process $program
