#requires -Version 7.0
param([Parameter(Mandatory)][string]$Folder,[switch]$ReviewFailed,[switch]$Temporal)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$d=(Resolve-Path -LiteralPath $Folder).Path
if(!$ReviewFailed){
    java '-Djava.awt.headless=true' "$PSScriptRoot/SequenceReport.java" $d
    if($LASTEXITCODE){throw "Sequence check failed"}
}
$flags=@{}
$variants=@('both','filter','aa')
if($Temporal){
    if($ReviewFailed){throw 'Strict validation required for temporal comparisons'}
    java '-Xmx1g' '-Djava.awt.headless=true' "$PSScriptRoot/TemporalReport.java" $d
    if($LASTEXITCODE){throw "Motion check failed"}
    $variants+=@('af2','af4')
}
foreach($variant in $variants){
    foreach($line in Get-Content "$d/$variant.log"){
        if($line -match '^SEQ (3900|4020|4210|4260|4309|4359|4400) (\d+) [01] ([01]) '){
            $flags["$variant-$($Matches[1])"]=@{af=[int]$Matches[2];aa=[int]$Matches[3]}
        }
    }
}
if($flags.Count -ne 7*$variants.Count){throw 'Missing comparison flags'}
$failed=0
foreach($line in Get-Content "$d/sequence.txt"){
    if($line -match '^FAIL bypass diverged (\w+-\d+) pixels=(\d+)$'){
        $flags[$Matches[1]].diff=[int]$Matches[2]
        $failed++
    }
}
if($ReviewFailed -and !$failed){throw 'Missing failure evidence'}
$page=(Get-Content "$PSScriptRoot/sequence.html" -Raw).Replace('/*FRAME_FLAGS*/{}',($flags|ConvertTo-Json -Compress))
if($Temporal){
    $page=$page.Replace('<button id="filter">仅过滤</button>','<button id="af2">2× 过滤</button><button id="af4">4× 过滤</button><button id="filter">8× 过滤</button>')
    $page=$page.Replace('四次独立','六次独立').Replace('四个模式','六个模式').Replace('合并效果','8× + 抗锯齿')
    $page=$page.Replace('href="sequence.txt"','href="temporal.txt"').Replace('查看统计','帧耗时与运动统计')
    $page=$page.Replace("mode='both'","mode='af2'")
    $rows=Get-Content -LiteralPath "$d/temporal-rows.html" -Raw
    $table=@"
<section><h2>帧耗时与移动细节</h2>
<div class="notes">帧耗时以毫秒计，分别显示中位数和 P95。转向含自动回退的帧。切换上方模式可高亮对应行。</div>
<div class="results"><table><thead><tr><th>模式</th><th>持枪 · 159 帧</th><th>转向 · 170 帧</th><th>相邻像素亮度差</th><th>运动对齐后帧间差</th></tr></thead>
<tbody>$rows</tbody></table></div>
<div class="notes">右两列取自相同的移动区域，亮度范围为 0–255。相邻像素亮度差反映局部对比度。帧间差越大，说明对齐运动后亮度变化越大，仍可能受照明、特效和匹配误差影响。<br>每档回放一次。另有生效帧数、切换窗口和完整指标可在上方统计文件中查看。</div></section>
"@
    $page=$page.Replace('<!--TEMPORAL-->',$table)
}
$page | Set-Content "$d/index.html" -Encoding utf8
& "$PSScriptRoot/check-sequence.ps1" -Folder $d
if($failed){throw "Diagnostic page only. $failed fallback comparisons failed."}
