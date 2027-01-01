# Opens the app on Windows and takes pictures of it, to see how it really looks there.
# Usage: windows_pictures.ps1 <folder of the app> <folder for the pictures> [steps of scale]
# With 2 steps the screen goes from 100% to 150%, as if somebody changed it in the settings.
param([string]$App, [string]$Out, [int]$Steps = 0, [string]$Theme = "system")
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Native {
  [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr kind);
  [DllImport("user32.dll")] public static extern int GetSystemMetrics(int which);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr window);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect area);
  [DllImport("user32.dll")] public static extern void mouse_event(uint what, int x, int y, uint data, UIntPtr extra);
  public struct Rect { public int Left, Top, Right, Bottom; }
  [DllImport("user32.dll")] static extern int GetDisplayConfigBufferSizes(uint what, out uint paths, out uint modes);
  [DllImport("user32.dll")] static extern int QueryDisplayConfig(uint what, ref uint paths, byte[] path, ref uint modes, byte[] mode, IntPtr none);
  [DllImport("user32.dll")] static extern int DisplayConfigSetDeviceInfo(byte[] packet);
  // What the settings of Windows do; it has no documented name.
  public static int Scale(int steps) {
    uint paths, modes;
    GetDisplayConfigBufferSizes(2, out paths, out modes);
    var path = new byte[72 * paths];
    var mode = new byte[64 * modes];
    int error = QueryDisplayConfig(2, ref paths, path, ref modes, mode, IntPtr.Zero);
    if (error != 0) return error;
    var packet = new byte[24];
    BitConverter.GetBytes(-4).CopyTo(packet, 0);
    BitConverter.GetBytes(24).CopyTo(packet, 4);
    Array.Copy(path, 0, packet, 8, 12);
    BitConverter.GetBytes(steps).CopyTo(packet, 20);
    return DisplayConfigSetDeviceInfo(packet);
  }
}
"@
# In real pixels, whatever the scale.
[Native]::SetThreadDpiAwarenessContext([IntPtr]-4) | Out-Null
if ($Steps -gt 0) {
  Set-DisplayResolution -Width 1920 -Height 1080 -Force
  Start-Sleep 2
  "scale: $([Native]::Scale($Steps))"
  Start-Sleep 3
}
New-Item -ItemType Directory -Force $Out | Out-Null

function Shot($Name) {
  $size = New-Object System.Drawing.Size ([Native]::GetSystemMetrics(0)), ([Native]::GetSystemMetrics(1))
  $picture = New-Object System.Drawing.Bitmap $size.Width, $size.Height
  $pen = [System.Drawing.Graphics]::FromImage($picture)
  $pen.CopyFromScreen([System.Drawing.Point]::Empty, [System.Drawing.Point]::Empty, $size)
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
New-Item -ItemType Directory -Force "$notes\.mandua" | Out-Null
[IO.File]::WriteAllText("$notes\.mandua\settings", "theme=$Theme`n")
# As the files of Windows show it.
[System.Drawing.Icon]::ExtractAssociatedIcon((Resolve-Path (Join-Path $App "mandua-gui.exe"))).ToBitmap().Save((Join-Path $Out "0-icon.png"))
$errors = Join-Path $Out "errors.txt"
$program = Start-Process -PassThru -RedirectStandardError $errors (Join-Path $App "mandua-gui.exe") "`"$notes`""
for ($i = 0; $i -lt 60 -and $program.MainWindowHandle -eq 0; $i++) {
  Start-Sleep -Milliseconds 500
  $program.Refresh()
}
if ($program.MainWindowHandle -eq 0) { throw "The app does not open" }
Start-Sleep 3
[Native]::SetForegroundWindow($program.MainWindowHandle) | Out-Null
$area = New-Object Native+Rect
[Native]::GetWindowRect($program.MainWindowHandle, [ref]$area) | Out-Null
"screen $([Native]::GetSystemMetrics(0))x$([Native]::GetSystemMetrics(1)), window $($area.Left),$($area.Top) to $($area.Right),$($area.Bottom)"
Shot "1-home"
# The mouse goes over the field of Home, whose edge has to stay as it was.
$across = [Native]::GetSystemMetrics(0) / 3
$down = $area.Top + ($area.Bottom - $area.Top) * 0.19
for ($i = 0; $i -lt 12; $i++) {
  [System.Windows.Forms.Cursor]::Position = New-Object System.Drawing.Point ([int]($across + 9 * $i)), ([int]$down)
  Start-Sleep -Milliseconds 40
}
Shot "1-home-pointed"
Press "{F10}"; Press "{DOWN}"; Shot "2-menu"
Press "{RIGHT}"; Press "{RIGHT}"; Press "{RIGHT}"; Shot "3-menu-view"
Press "{ESC}"; Press "{ESC}"
Press "^," 2000; Shot "4-settings"
Press "{ESC}"
Press "^f"; Press "^e" 1500; Shot "5-note"
Press "{ESC}"
foreach ($name in "Add Another Device", "Connect an Always", "About Mandu") {
  Press "^+p"; Press $name; Press "{ENTER}" 2500
  Shot "6-$($name.Split(' ')[0].ToLower())"
  Press "{ESC}"
}
# A task reminds within two minutes, and is ticked from its notification.
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, WindowsBase
$asked = Get-Date
$due = (Get-Date).AddMinutes(1).ToString("'due:'yyyy-MM-dd 'at:'HH:mm")
[IO.File]::WriteAllText("$notes\Garden.md", "- [ ] Water the plants $due`n")
# A notification is in no list of windows, nor says what it has. Windows notes that it
# showed it, in the corner above the taskbar.
$button = $null
for ($i = 0; $i -lt 130 -and $null -eq $button; $i++) {
  Start-Sleep 1
  $shown = Get-WinEvent -FilterHashtable @{ LogName = "Microsoft-Windows-PushNotification-Platform/Operational"; Id = 3153; StartTime = $asked } -ErrorAction SilentlyContinue |
    Where-Object { $_.Message -match "apojomovsky.Mandua" }
  if ($shown) {
    Start-Sleep 2
    $corner = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea
    $times = 1 + 0.25 * $Steps
    $button = New-Object System.Drawing.Point ([int]($corner.Right - 283 * $times)), ([int]($corner.Bottom - 45 * $times))
  }
}
Shot "7-reminder"
if ($null -eq $button) {
  # Why, as nobody can look at that computer.
  "The app said:"; Get-Content $errors
  "Windows on the screen:"
  [System.Windows.Automation.AutomationElement]::RootElement.FindAll("Children", [System.Windows.Automation.Condition]::TrueCondition) | ForEach-Object { "  $($_.Current.Name) [$($_.Current.ClassName)]" }
  "What Windows noted about notifications:"
  Get-WinEvent -LogName "Microsoft-Windows-PushNotification-Platform/Operational" -MaxEvents 30 -ErrorAction SilentlyContinue | ForEach-Object { "  $($_.Id) $($_.Message)" }
  "Services:"; Get-Service "Wpn*" | ForEach-Object { "  $($_.Name) $($_.Status)" }
  throw "No notification came"
}
[System.Windows.Forms.Cursor]::Position = $button
Start-Sleep -Milliseconds 300
[Native]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero)
[Native]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero)
for ($i = 0; $i -lt 20 -and (Get-Content "$notes\Garden.md") -notmatch "\[x\]"; $i++) { Start-Sleep 1 }
Shot "8-reminder-done"
if ((Get-Content "$notes\Garden.md") -notmatch "\[x\]") { throw "The notification did not tick the task" }
Stop-Process $program
