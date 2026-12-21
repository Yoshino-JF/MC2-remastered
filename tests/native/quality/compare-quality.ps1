#requires -Version 7.0
# Offline only. With no Candidate this audits a single reference, never an A/B result.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Reference,[string]$Candidate,
      [Parameter(Mandatory)][ValidateSet('Effects','TextureCache')][string]$Kind)
$ErrorActionPreference='Stop'
$folders=@((Resolve-Path -LiteralPath $Reference).Path)
if($Candidate){
    $folders+=(Resolve-Path -LiteralPath $Candidate).Path
    if($folders[0] -eq $folders[1]){throw 'Two distinct replay directories required'}
}
$checks=@{}
function Compare-Value([string]$key,[string]$value){
    if(!$value){throw "Missing $key"}
    if($checks.ContainsKey($key)){
        if($checks[$key] -cne $value){throw "Replay mismatch at $key"}
    }else{$checks[$key]=$value}
}
function Read-FrameHash([string]$file){
    $path=Join-Path $dir $file
    if((Get-Item -LiteralPath $path).Length -ne 3686400){throw "Bad 1280x720 capture $file"}
    $h=(Get-FileHash -LiteralPath $path).Hash
    Compare-Value $file $h
    $h
}
function Read-Events([string]$tag,[int]$frames){
    $lines=Get-Content -LiteralPath "$dir/$tag.log"
    $pass=@($lines -match "^PASS GLES2 frames=$frames .* programs=\d+")
    if($pass.Count -ne 1){throw "Missing game completion $tag"}
    Compare-Value "$tag events" ($pass[0] -replace ' color_bins=.*$','')
    $lines
}
function Test-EffectRun([bool]$test){
    $cfg=Get-Content -LiteralPath "$dir/sequence-config.json" -Raw | ConvertFrom-Json
    if(!$cfg.IsolateAA -or $cfg.Temporal -or $cfg.ClockHz -ne 60 -or $cfg.Width -ne 1280 -or
       $cfg.Height -ne 720 -or $cfg.Sync -ne 'glFinish' -or [bool]$cfg.GpuWait -ne $test -or
       (($cfg.Modes | Sort-Object) -join ',') -ne 'aa,base,fx,lite'){throw 'Unexpected effects configuration'}
    Compare-Value 'shader' (Get-FileHash -LiteralPath "$dir/edge.frag").Hash
    $report=Get-Content -LiteralPath "$dir/effects.txt"
    if(@($report -match ' leaks=0$').Count -ne 21){throw 'Missing pixel protection checks'}
    $base=@{};$decisions=@{30=@{aa=$true;lite=$true};60=@{aa=$true;lite=$true}}
    foreach($mode in 'base','aa','lite','fx'){
        $log=Read-Events $mode 4400
        Compare-Value 'GPU and driver' (($log -match '^TARGET ') -join ' ')
        $rows=@($log -match '^SEQ ')
        if($rows.Count -ne 650){throw "Sample count $mode"}
        $ns=[long[]]::new(650)
        $flags=for($i=0;$i -lt 650;$i++){
            if($rows[$i] -notmatch '^SEQ (\d+) 0 ([01]) ([01]) ([1-9]\d*)$' -or [int]$Matches[1] -ne 3751+$i){
                throw "Invalid measurement $mode $i"
            }
            $ns[$i]=[long]$Matches[4]
            $Matches[2]+$Matches[3]
        }
        Compare-Value "$mode eligibility" ($flags -join ',')
        $sync=@($log -match '^GPU_WAIT ')
        $active=@($flags -eq '11').Count
        if($mode -eq 'base' -and $active){throw 'Baseline unexpectedly composed'}
        if($mode -ne 'base'){Compare-Value 'common composition' ($flags -join ',')}
        if($test){
            $extra=if($mode -eq 'fx'){15}elseif($mode -eq 'base'){0}else{3}
            if($sync.Count -ne 1 -or $sync[0] -ne "GPU_WAIT transfers=$(2*($active+$extra))"){throw "Unexpected GPU waits $mode"}
        }elseif($sync.Count){throw 'Reference enabled fences'}
        foreach($n in 3900,4020,4210,4260,4309,4359,4400){
            $tag="$mode-$n"
            $actual=Read-FrameHash "$tag.rgba"
            if($mode -eq 'base'){continue}
            if($n -in 3900,4309,4359){
                if($flags[$n-3751] -ne '11' -or (Read-FrameHash "$tag-source.rgba") -ne $checks["base-$n.rgba"]){throw "Scene source $tag"}
                Compare-Value "mask $n" (Read-FrameHash "$tag-mask.rgba")
                if($mode -eq 'fx'){foreach($p in 4,8,16,64){$null=Read-FrameHash "$tag-$p.rgba"}}
            }elseif($flags[$n-3751][1] -ne '0' -or $actual -ne $checks["base-$n.rgba"]){throw "Fallback $tag"}
        }
        foreach($window in 'hold','turn'){
            $ix=if($window -eq 'hold'){50..208}else{532..619}
            if($mode -ne 'base' -and @($flags[$ix] -ne '11').Count){throw "Bypass inside $window"}
            $times=@($ns[$ix] | Sort-Object)
            $count=$times.Count
            $median=($times[[math]::Floor(($count-1)/2)]+$times[[math]::Floor($count/2)])/2e6
            $p95=$times[[math]::Ceiling(.95*$count)-1]/1e6
            if($mode -eq 'base'){$base[$window]=$median}
            $delta=$median-$base[$window]
            if($mode -in 'aa','lite'){
                foreach($fps in 30,60){
                    if($delta -gt 100/$fps -or $p95 -gt 1000/$fps){$decisions[$fps][$mode]=$false}
                }
            }
            '{0} {1} median={2:F3}ms P95={3:F3}ms deltaMedian={4:F3}ms' -f $window,$mode,$median,$p95,$delta
        }
    }
    foreach($fps in 30,60){
        $tier=if($decisions[$fps].aa){'full'}elseif($decisions[$fps].lite){'lite'}else{'off'}
        $line="AA recommended $($fps)Hz=$tier"
        if($line -notin $report){throw "Budget disagreement $line"}
        $line
    }
}
function Test-TextureRun([bool]$test){
    $summary=Get-Content -LiteralPath "$dir/cache.txt"
    if('PASS texture cache replay' -notin $summary){throw 'Incomplete texture regression'}
    $sliced=$false
    foreach($scene in 'menu','prison','oil'){
        $variants=if($scene -eq 'menu'){'control','cold'}else{'control','cold','warm','repair','off'}
        foreach($variant in $variants){
            $tag="$scene-$variant"
            $hash=Read-FrameHash "$tag.bin"
            $log=Read-Events $tag (@{menu=330;prison=2375;oil=3900}[$scene])
            if($variant -eq 'control'){continue}
            if($variant -eq 'off' -or $scene -eq 'menu'){
                if($hash -ne $checks["$scene-control.bin"]){throw "Original mismatch $tag"}
                if($variant -eq 'off'){continue}
            }elseif($hash -ne $checks["$scene-cold.bin"] -or $hash -eq $checks["$scene-control.bin"]){throw "Enhanced mismatch $tag"}
            $stats=@($log -match '^AUTOTEX ')
            if($stats.Count -ne 1 -or "$scene $variant $($stats[0])" -notin $summary){throw "Missing counters $tag"}
            $c=@{}
            foreach($match in [regex]::Matches($stats[0],'(\w+)=(\d+)')){$c[$match.Groups[1].Value]=[long]$match.Groups[2].Value}
            if($c.errors -ne 0 -or $c.skipped -ne 0 -or $c.restored -ne $c.draws -or
               [int]$c.chunkKiB -ne 2048*[int]$test){throw "Texture state $tag"}
            if($scene -eq 'menu'){
                if($c.submitted -ne 0 -or $c.draws -ne 0){throw 'Menu processed'}
                continue
            }
            if($c.stripes -gt 0){$sliced=$true}
            if($test -and ($c.steps -ne ($c.uploads+$c.stripes) -or !$c.stripes)){
                throw "No verified split upload $tag"
            }
            if(!$c.uploads -or !$c.draws -or $c.completed -ne $c.submitted -or
               $c.completed -ne ($c.hits+$c.built) -or $c.corrupt -ne [int]($variant -eq 'repair') -or
               ($variant -ne 'cold' -and $c.built -ne $c.corrupt)){throw "Cache coverage $tag"}
            Compare-Value "$tag jobs" "$($c.hits)/$($c.built)/$($c.completed)"
            "$tag uploads=$($c.uploads) stripes=$([int]$c.stripes) maxUs=$($c.maxUploadUs) totalUs=$($c.uploadUs) mipMaxUs=$([long]$c.maxMipUs)"
        }
    }
    if($sliced -ne $test){throw 'Unexpected stripe coverage'}
}
for($index=0;$index -lt $folders.Count;$index++){
    $dir=$folders[$index]
    Write-Output $dir
    Compare-Value 'inputs' (Get-FileHash -LiteralPath "$dir/inputs.json").Hash
    if($Kind -eq 'Effects'){Test-EffectRun ($index -eq 1)}
    else{Test-TextureRun ($index -eq 1)}
}
if($Candidate){"PASS $Kind paired integrity. Review timing and coverage separately."}
else{"PASS $Kind reference only. No candidate measured."}
