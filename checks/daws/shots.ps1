Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$env:NF_OUT = "C:\nfo"; New-Item -Force -ItemType Directory C:\nfo | Out-Null
function Shot($n) { $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds; $p = New-Object System.Drawing.Bitmap $b.Width, $b.Height; $g = [System.Drawing.Graphics]::FromImage($p); try { $g.CopyFromScreen(0, 0, 0, 0, $p.Size) } catch { "no picture: $_" }
  $m = New-Object System.IO.MemoryStream; $p.Save($m, [System.Drawing.Imaging.ImageFormat]::Jpeg); Write-Host "PICTURE $($n -replace ' ','_').jpg $([Convert]::ToBase64String($m.ToArray()))" }
