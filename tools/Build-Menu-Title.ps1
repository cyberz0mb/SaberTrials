param(
    [Parameter(Mandatory)] [string]$FontPath,
    [string]$OutputPath = (Join-Path $PSScriptRoot '../ui/assets/sabertrials/main/starwars.png')
)
# Typeset the title from a local SF Distant Galaxy font. Only the rendered
# wordmark is needed at runtime. No font installation or font file in the mod.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$fonts = [Drawing.Text.PrivateFontCollection]::new()
$fonts.AddFontFile((Resolve-Path -LiteralPath $FontPath).Path)
$bitmap = [Drawing.Bitmap]::new(2048,256,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [Drawing.Graphics]::FromImage($bitmap)
$g.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
$shape = [Drawing.Drawing2D.GraphicsPath]::new()
$shape.AddString('STAR WARS',$fonts.Families[0],0,240,[Drawing.PointF]::Empty,[Drawing.StringFormat]::GenericTypographic)
$box = $shape.GetBounds()
$scale = 1512/$box.Width
$matrix = [Drawing.Drawing2D.Matrix]::new($scale,0,0,$scale,1024-($box.X+$box.Width/2)*$scale,126-($box.Y+$box.Height/2)*$scale)
$shape.Transform($matrix)
function Add-TitleStroke([float]$Width,[Drawing.Color]$Color) {
    $pen = [Drawing.Pen]::new($Color,$Width)
    $pen.LineJoin = [Drawing.Drawing2D.LineJoin]::Round
    $g.DrawPath($pen,$shape)
    $pen.Dispose()
}
try {
    # Cool edge light and a dark keyline keep the face distinct over bright bays.
    foreach ($w in 82,64,48,36,26,18) {
        Add-TitleStroke $w ([Drawing.Color]::FromArgb([int](570/$w),0,201,255))
    }
    Add-TitleStroke 15 ([Drawing.Color]::FromArgb(244,5,33,49))
    Add-TitleStroke 8 ([Drawing.Color]::FromArgb(255,32,224,255))
    $face = [Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Point]::new(0,40),[Drawing.Point]::new(0,212),
              [Drawing.Color]::White,[Drawing.Color]::Cyan)
    $stops = [Drawing.Drawing2D.ColorBlend]::new(6)
    $stops.Positions = [single[]]@(0,.29,.51,.535,.91,1)
    $stops.Colors = [Drawing.Color[]]@('#ffffff','#f2fcff','#d0efff','#9cd7ed','#eafcff','#86ebff' |
        ForEach-Object { [Drawing.ColorTranslator]::FromHtml($_) })
    $face.InterpolationColors = $stops
    $g.FillPath($face,$shape)
    $face.Dispose()
    # Short mirrored amber rails echo the breaks in the Saber Trials frame.
    foreach ($side in -1,1) {
        foreach ($w in 32,16,7) {
            $pen = [Drawing.Pen]::new([Drawing.Color]::FromArgb(@{32=24;16=65;7=255}[$w],255,198,55),$w)
            $g.DrawLine($pen,(1024+$side*815),127,(1024+$side*994),127)
            $pen.Dispose()
        }
        $pen = [Drawing.Pen]::new([Drawing.Color]::FromArgb(255,52,224,255),7)
        $g.DrawLine($pen,(1024+$side*807),108,(1024+$side*849),108)
        $pen.Dispose()
    }
    $file = [IO.Path]::GetFullPath($OutputPath)
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file)) | Out-Null
    $bitmap.Save($file,[Drawing.Imaging.ImageFormat]::Png)
} finally {
    $matrix.Dispose()
    $shape.Dispose()
    $g.Dispose()
    $bitmap.Dispose()
    $fonts.Dispose()
}
