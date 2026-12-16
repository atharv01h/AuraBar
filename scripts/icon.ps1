$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$sizes=16,24,32,48,64,128,256
$icons=foreach($n in $sizes){
 $b=New-Object Drawing.Bitmap($n,$n)
 $g=[Drawing.Graphics]::FromImage($b)
 $g.SmoothingMode='AntiAlias'
 $g.ScaleTransform(($n/256.0),($n/256.0))
 $p=New-Object Drawing.Drawing2D.GraphicsPath
 $p.AddArc(8,8,112,112,180,90);$p.AddArc(136,8,112,112,270,90)
 $p.AddArc(136,136,112,112,0,90);$p.AddArc(8,136,112,112,90,90);$p.CloseFigure()
 $g.FillPath([Drawing.Brushes]::MidnightBlue,$p)
 $brush=New-Object Drawing.Drawing2D.LinearGradientBrush([Drawing.Point]::new(64,60),[Drawing.Point]::new(190,190),[Drawing.Color]::Aquamarine,[Drawing.Color]::MediumPurple)
 $pen=New-Object Drawing.Pen($brush,29)
 $pen.StartCap='Round';$pen.EndCap='Round';$pen.LineJoin='Round'
 $g.DrawLines($pen,[Drawing.Point[]]@([Drawing.Point]::new(53,184),[Drawing.Point]::new(128,55),[Drawing.Point]::new(203,184)))
 $g.FillEllipse([Drawing.Brushes]::White,108,145,40,40)
 $ms=New-Object IO.MemoryStream
 $b.Save($ms,[Drawing.Imaging.ImageFormat]::Png)
 ,$ms.ToArray()
 $g.Dispose();$b.Dispose();$ms.Dispose();$pen.Dispose();$p.Dispose();$brush.Dispose()
}
$w=[IO.BinaryWriter]::new([IO.File]::Create("$PSScriptRoot\..\resources\Aura.ico"))
$w.Write([int]65536);$w.Write([int16]$sizes.Count)
$offset=6+16*$sizes.Count
for($i=0;$i -lt $sizes.Count;$i++){
 $w.Write([int](257*($sizes[$i]%256)));$w.Write([int16]1);$w.Write([int16]32)
 $w.Write([int]$icons[$i].Length);$w.Write([int]$offset);$offset+=$icons[$i].Length
}
foreach($bytes in $icons){$w.Write([byte[]]$bytes)}
$w.Dispose()
