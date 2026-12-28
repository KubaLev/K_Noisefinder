Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public class W {
  public delegate bool P(IntPtr h, IntPtr l); public struct R { public int L, T, Ri, B; }
  [DllImport("user32.dll")] public static extern bool EnumWindows(P p, IntPtr l); [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h); [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y); [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint x, uint y, uint d, IntPtr e);
  public static string All() { var o = new StringBuilder(); EnumWindows((h, l) => { if (IsWindowVisible(h)) { var s = new StringBuilder(300); GetWindowText(h, s, 300); R r; GetWindowRect(h, out r); if (s.Length > 0) o.AppendLine(h + "|" + s + "|" + r.L + "|" + r.T + "|" + r.Ri + "|" + r.B); } return true; }, IntPtr.Zero); return o.ToString(); }
}
"@
function Shot($n) { $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds; $p = New-Object System.Drawing.Bitmap $b.Width, $b.Height; $g = [System.Drawing.Graphics]::FromImage($p); $g.CopyFromScreen(0, 0, 0, 0, $p.Size); $p.Save("$env:NF_OUT\$n.png") }
for ($i = 0; $i -lt 60 -and -not (Test-Path "$env:NF_OUT\ready.txt"); $i++) {
  Start-Sleep 1; if ($i -eq 25) { Shot "screen 0 waiting" }
  if ($i % 5 -eq 4) { $q = ([W]::All() -split "`r?`n" | Where-Object { $_ -match "^\d+\|(REAPER|Portable [Ii]nstallation)\|" } | Select-Object -First 1) -split "\|"      # REAPER's first questions: search the usual plugin folders, yes; choose a sound card, no
    if ($q.Count -ge 6) { "question: $($q[1])"; [W]::SetForegroundWindow([IntPtr][long]$q[0]) | Out-Null; Start-Sleep -Milliseconds 300; [System.Windows.Forms.SendKeys]::SendWait($(if ($q[1] -eq "REAPER") { "n" } else { "y" })) } }
}
if (-not (Test-Path "$env:NF_OUT\ready.txt")) { Shot "screen 1 stuck"; [W]::All(); "x" > "$env:NF_OUT\end.txt" }
Shot "screen 1 open"; $all = [W]::All(); $all
$w = ($all -split "`r?`n" | Where-Object { $_ -match "K_Noisefinder" } | Select-Object -First 1) -split "\|"
if ($w.Count -ge 6) {
  [W]::SetForegroundWindow([IntPtr][long]$w[0]) | Out-Null; Start-Sleep 1; $k = ([int]$w[4] - [int]$w[2]) / 960; $x = [int]([int]$w[2] + 626 * $k); $y = [int]([int]$w[5] - 608 * $k); "click $x $y"
  [W]::SetCursorPos($x, $y) | Out-Null; Start-Sleep -Milliseconds 300; [W]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 80; [W]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero); Start-Sleep 4; Shot "screen 2 file box"
  [System.Windows.Forms.SendKeys]::SendWait("$env:NF_PARTS\s3.wav"); Start-Sleep 1; [System.Windows.Forms.SendKeys]::SendWait("{ENTER}")
}
for ($i = 0; $i -lt 100 -and -not (Test-Path "$env:NF_OUT\loaded.txt"); $i++) { Start-Sleep 1 }
Shot "screen 4 loaded"
