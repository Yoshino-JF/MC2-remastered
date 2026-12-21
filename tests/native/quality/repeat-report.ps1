#requires -Version 7.0
# Validate a second, reordered AF-only benchmark without strip readback.
param([Parameter(Mandatory)][string]$Reference,[Parameter(Mandatory)][string]$Folder)
$ErrorActionPreference='Stop'
$a=(Resolve-Path -LiteralPath $Reference).Path
$b=(Resolve-Path -LiteralPath $Folder).Path
if($a -eq $b){throw 'Independent replay required'}
if((Get-FileHash "$a/inputs.json").Hash -ne (Get-FileHash "$b/inputs.json").Hash){throw 'Different inputs'}
$ref=Get-Content -Raw "$a/sequence-config.json"|ConvertFrom-Json
$test=Get-Content -Raw "$b/sequence-config.json"|ConvertFrom-Json
if(!$ref.Temporal -or $test.Temporal -or !$ref.IsolateAA -or !$test.IsolateAA){throw 'Expected temporal reference and no-strip repeat'}
if(($test.Modes -join ',') -ne 'filter,af2,af4,base'){throw 'Incorrect playback order'}
$summary=foreach($mode in 'base','af2','af4','filter'){
    $expected=Get-Content "$a/$mode.log"
    $actual=Get-Content "$b/$mode.log"
    foreach($pattern in '^PASS GLES2 ','^QUALITY considered=','^QUALITY enabled=','^SUMMARY mode='){
        $r=@($expected -match $pattern);$s=@($actual -match $pattern)
        if($r.Count -ne 1 -or $s.Count -ne 1 -or $r[0] -ne $s[0]){throw "Runtime mismatch $mode $pattern"}
    }
    $x=@($expected -match '^SEQ ');$y=@($actual -match '^SEQ ')
    if($x.Count -ne 650 -or $y.Count -ne 650){throw "Window length $mode"}
    $times=@{}
    for($j=0;$j -lt $x.Count;$j++){
        $i=$j+3751
        if($y[$j] -notmatch '^SEQ (\d+) (\d+) ([01]) ([01]) (\d+)$' -or [int]$Matches[1] -ne $i){
            throw "Frame order $mode $i"
        }
        $times[$i]=[long]$Matches[5]
        if($times[$i] -le 0 -or ($x[$j] -replace ' \d+$','') -ne ($y[$j] -replace ' \d+$','')){
            throw "State mismatch $mode $i"
        }
    }
    foreach($shot in 3900,4020,4210,4260,4309,4359,4400){
        $name="$mode-$shot.rgba"
        if((Get-FileHash "$a/$name").Hash -ne (Get-FileHash "$b/$name").Hash){throw "Pixels differ $name"}
    }
    "PASS $mode 650 flags and 7 RGBA captures identical"
    foreach($range in @(@('hold',3801,3959),@('fire',3961,4140),@('turn',4201,4370),@('active',4283,4370))){
        $sample=@($range[1]..$range[2] | ForEach-Object { $times[$_] } | Sort-Object)
        $n=$sample.Count
        $median=($sample[[math]::Floor(($n-1)/2)]+$sample[[math]::Floor($n/2)])/2e6
        $p95=$sample[[math]::Ceiling(0.95*$n)-1]/1e6
        '{0} {1} n={2} median_ms={3:F3} p95_ms={4:F3}' -f $mode,$range[0],$n,$median,$p95
    }
}
$summary | Tee-Object -FilePath "$b/repeat.txt"
