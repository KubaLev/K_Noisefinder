Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$env:NF_OUT = "C:\nfo"; New-Item -Force -ItemType Directory C:\nfo | Out-Null
function Shot($n) { $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds; $p = New-Object System.Drawing.Bitmap $b.Width, $b.Height; $g = [System.Drawing.Graphics]::FromImage($p); try { $g.CopyFromScreen(0, 0, 0, 0, $p.Size) } catch { "no picture: $_" }
  $m = New-Object System.IO.MemoryStream; $p.Save($m, [System.Drawing.Imaging.ImageFormat]::Jpeg); Write-Host "PICTURE $($n -replace ' ','_').jpg $([Convert]::ToBase64String($m.ToArray()))" }

Add-Type -Namespace N -Name M -MemberDefinition '[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y); [DllImport("user32.dll")] public static extern void mouse_event(int f, int x, int y, int d, int e);'
function Click($x, $y, [switch]$twice) { [N.M]::SetCursorPos($x, $y) | Out-Null; Start-Sleep -Milliseconds 300; foreach ($i in 1..$(if ($twice) { 2 } else { 1 })) { [N.M]::mouse_event(2, 0, 0, 0, 0); Start-Sleep -Milliseconds 60; [N.M]::mouse_event(4, 0, 0, 0, 0); Start-Sleep -Milliseconds 60 }; Start-Sleep 1 }
function Keys($k) { [System.Windows.Forms.SendKeys]::SendWait($k); Start-Sleep 1 }
