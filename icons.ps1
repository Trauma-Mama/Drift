# Make the two original multiresolution tray icons. No image files are needed.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
function Write-DriftIcon([string]$FileName, [string]$Fill, [string]$Ink) {
    $sizes = 16,20,24,32,40,48,64
    $icons = foreach ($size in $sizes) {
        $bitmap = [Drawing.Bitmap]::new($size, $size)
        $g = [Drawing.Graphics]::FromImage($bitmap)
        $g.SmoothingMode = 'AntiAlias'
        $g.PixelOffsetMode = 'Half'
        $g.ScaleTransform($size / 32.0, $size / 32.0)
        $brush = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml($Fill))
        $line = [Drawing.Pen]::new([Drawing.ColorTranslator]::FromHtml($Ink),3.0)
        $line.StartCap = $line.EndCap = 'Round'
        $g.FillEllipse($brush,0,0,32,32)
        $h = 2,6,10,5,2
        for ($i=0; $i -lt 5; $i++) {
            $x = 6+5*$i
            $g.DrawLine($line,$x,(16-$h[$i]),$x,(16+$h[$i]))
        }
        $mem = [IO.MemoryStream]::new()
        $bitmap.Save($mem,[Drawing.Imaging.ImageFormat]::Png)
        [pscustomobject]@{Size=$size; Data=$mem.ToArray()}
        $line.Dispose()
        $brush.Dispose()
        $g.Dispose()
        $bitmap.Dispose()
        $mem.Dispose()
    }
    $w = [IO.BinaryWriter]::new([IO.File]::Create($FileName))
    try {
        $w.Write([uint16]0)
        $w.Write([uint16]1)
        $w.Write([uint16]$icons.Count)
        $pos = 6+16*$icons.Count
        foreach($icon in $icons) {
            $w.Write([byte]$icon.Size)
            $w.Write([byte]$icon.Size)
            $w.Write([uint16]0)
            $w.Write([uint16]1)
            $w.Write([uint16]32)
            $w.Write([int]$icon.Data.Length)
            $w.Write([int]$pos)
            $pos += $icon.Data.Length
        }
        foreach($icon in $icons) { $w.Write([byte[]]$icon.Data) }
    } finally { $w.Dispose() }
}
Write-DriftIcon "$PSScriptRoot\still.ico" '#173C3C' '#91F1DB'
Write-DriftIcon "$PSScriptRoot\active.ico" '#93EBD1' '#0D292A'
