$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$outDir = Join-Path $PSScriptRoot 'figures'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$root = if (Test-Path (Join-Path $PSScriptRoot 'dory-trace/trace_all.jsonl')) {
    $PSScriptRoot
} else {
    Split-Path $PSScriptRoot -Parent
}
$navy = '#14243C'
$muted = '#445B73'
$teal = '#06796F'
$blue = '#315F9C'
$orange = '#B45D21'
$grid = '#D8E2ED'

function Color([string]$hex) { [Drawing.ColorTranslator]::FromHtml($hex) }
function Label($s, $x, $y, $size, $color = $navy, [switch]$Bold) {
    $weight = if ($Bold) { 'Bold' } else { 'Regular' }
    $font = [Drawing.Font]::new('Segoe UI', $size, $weight, [Drawing.GraphicsUnit]::Pixel)
    $brush = [Drawing.SolidBrush]::new((Color $color))
    try { $canvas.DrawString([string]$s, $font, $brush, [single]$x, [single]$y) }
    finally { $font.Dispose(); $brush.Dispose() }
}
function Rect($x, $y, $w, $h, $color) {
    $brush = [Drawing.SolidBrush]::new((Color $color))
    try { $canvas.FillRectangle($brush, [single]$x, [single]$y, [single]$w, [single]$h) }
    finally { $brush.Dispose() }
}
function Line($x1, $y1, $x2, $y2, $color, $width = 2) {
    $pen = [Drawing.Pen]::new((Color $color), $width)
    try { $canvas.DrawLine($pen, [single]$x1, [single]$y1, [single]$x2, [single]$y2) }
    finally { $pen.Dispose() }
}
function Dot($x, $y, $color) {
    $brush = [Drawing.SolidBrush]::new((Color $color))
    try { $canvas.FillEllipse($brush, [single]($x-9), [single]($y-9), 18, 18) }
    finally { $brush.Dispose() }
}
function Figure($file, $title, $subtitle, $draw) {
    $bitmap = [Drawing.Bitmap]::new(1500, 900)
    $canvas = [Drawing.Graphics]::FromImage($bitmap)
    try {
        $canvas.Clear((Color '#F7FAFD'))
        $canvas.SmoothingMode = 'AntiAlias'
        $canvas.TextRenderingHint = 'AntiAliasGridFit'
        Rect 70 60 58 8 $teal
        Label $title 67 85 51 $navy -Bold
        Label $subtitle 69 155 25 $muted
        & $draw
        Line 70 796 1430 796 $grid
        Label 'AGENTAGORA  /  DORY CPU STUDY' 70 818 22 $muted -Bold
        $bitmap.Save((Join-Path $outDir $file), [Drawing.Imaging.ImageFormat]::Png)
    } finally { $canvas.Dispose(); $bitmap.Dispose() }
}

$trace = @(Get-Content (Join-Path $root 'dory-trace/trace_all.jsonl') | ConvertFrom-Json)
$payload = ($trace | Select-Object -First 1).recurrent_weight_bytes / 1e6
$bench = @(Get-Content (Join-Path $root 'dory-trace/benchmark-fixed.jsonl') | ConvertFrom-Json)

Figure '01-cache-capacity.png' 'Could the recurrent block fit in cache?' 'Tensor payload and illustrative last-level cache capacities, in decimal MB' {
    $ys = @(286, 400, 514)
    $values = @(32, 64, $payload)
    $labels = @('Illustrative 32 MB LLC', 'Illustrative 64 MB LLC', 'Dory recurrent block')
    for ($i=0; $i -lt 3; $i++) {
        $v = $values[$i]
        $y = $ys[$i]
        $brushColor = if ($i -eq 2) { $teal } else { $blue }
        Label $labels[$i] 70 ($y+5) 25 $navy -Bold
        Rect 385 $y ($v*0.72) 48 $brushColor
        $formatted = $v.ToString('N0', [Globalization.CultureInfo]::InvariantCulture)
        Label "$formatted MB" (402+$v*0.72) ($y+5) 26 $navy -Bold
    }
    Label 'The recurrent weights are about 40 times larger than a 32 MB LLC.' 70 641 29 $navy -Bold
    Label 'Linear scale. The comparison tests capacity for full residency. Cache traffic was not measured.' 70 707 24 $muted
}

Figure '02-replay-agreement.png' 'Two loops already match 102 of 105 positions' 'Same-prefix greedy agreement with the four-loop reference' {
    $xs = @(235, 560, 885, 1210)
    for ($count=99; $count -le 105; $count++) {
        $y = 621 - ($count-99)*50
        Label ([string]$count) 70 ($y-15) 20 $muted
        Line 135 $y 1410 $y $grid
    }
    for ($i=0; $i -lt 4; $i++) {
        $idx = $i
        $count = @($trace | Where-Object { $_.greedy_per_depth[$idx] -eq $_.greedy_per_depth[3] }).Count
        $x = $xs[$i]
        $y = 621 - ($count-99)*50
        Dot $x $y $teal
        Label "$count / 105" ($x-53) ($y-47) 25 $navy -Bold
        Label ('Fixed ' + ($i+1)) ($x-42) 644 24 $muted -Bold
    }
    Label 'The offline rule at threshold 0.08 selected two loops at every position.' 70 716 25 $navy -Bold
    Label '3 prompts. All four loops execute in the trace.' 70 752 22 $muted
}

Figure '03-generation-latency.png' 'Observed latency varies by question and depth' 'Median wall-clock seconds per answer, CPU batch 1, two repeats per point' {
    $keys = @('multiplication', 'ordering', 'remainder', 'units')
    $names = @('Multiplication', 'Median', 'Remainder', 'Unit conversion')
    $policies = @('fixed-1', 'fixed-2', 'fixed-4')
    $colors = @($teal, $blue, $orange)
    for ($tick=0; $tick -le 140; $tick+=20) {
        $x = 295 + $tick*7.4
        Line $x 275 $x 675 $grid
        Label ([string]$tick) ($x-10) 681 19 $muted
    }
    for ($i=0; $i -lt $keys.Count; $i++) {
        $y = 285 + $i*94
        Label $names[$i] 70 ($y+11) 24 $navy -Bold
        for ($d=0; $d -lt $policies.Count; $d++) {
            $row = $bench | Where-Object { $_.prompt_id -eq $keys[$i] -and $_.policy -eq $policies[$d] }
            $value = $row.median_ms/1000
            Rect 295 ($y+$d*20) ($value*7.4) 15 $colors[$d]
        }
    }
    for ($d=0; $d -lt $policies.Count; $d++) {
        $x = 315 + $d*230
        Rect $x 220 23 23 $colors[$d]
        Label $policies[$d] ($x+30) 216 23 $muted
    }
    Label 'Exploratory run under concurrent load. Answer lengths varied and some reached the token cap.' 70 732 24 $muted
}
