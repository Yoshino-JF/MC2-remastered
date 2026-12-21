# Dot-sourced by runtime.ps1 inside its disposable, device-checked directory.
foreach($scene in $Scenes){
    $frame=@{menu=330;prison=2375;oil=3900;burst=4020}[$scene]
    $scenario=if($scene -in 'oil','burst'){4}else{2}
    $seed=if($scenario -eq 4){'cp seed/slot? profile/ &&'}else{''}
    $cache="$p/cache-$scene"
    Invoke-RuntimeAdb shell mkdir -m 700 $cache
    try{
        $variants=if($scene -eq 'menu'){'control','cold'}else{'control','cold','warm','repair','off'}
        foreach($variant in $variants){
            Confirm-IdleDevice
            $enabled=$variant -notin 'control','off'
            $option=if($enabled){"RD_TEXTURE_CACHE=$cache RD_UPLOAD_KIB=$UploadKiB"}else{''}
            if($variant -eq 'repair'){
                Invoke-RuntimeAdb shell "cd $cache && for f in edge2-v1-*.rdtc; do test -f `"`$f`" && echo truncated > `"`$f`"; break; done"
            }
            $stem="$d/$scene-$variant"
            $cmd="cd $p && rm -f profile/slot? profile/pending output.bin && $seed LD_LIBRARY_PATH=$p RD_TEST_SIZE=1280x720 $option RD_RATE_TEST=60 RD_TEST_PROFILE=$p/profile ./run game.so sample.bin $frame output.bin 155 $scenario 2>&1"
            Write-Output "RUN $scene $variant"
            try{Invoke-RuntimeAdb shell $cmd | Set-Content "$stem.log"}
            catch{Get-Content "$stem.log" -Tail 12;throw}
            if(!(Select-String -Path "$stem.log" -Pattern "^PASS GLES2 frames=$frame " -Quiet)){
                Get-Content "$stem.log" -Tail 10;throw "Incomplete $scene $variant"
            }
            Invoke-RuntimeAdb pull "$p/output.bin" "$stem.bin" | Out-Null
            if((Get-Item "$stem.bin").Length -ne 3686400){throw 'image size'}
            $hash=(Get-FileHash "$stem.bin").Hash
            if($variant -eq 'control'){$base=$hash;continue}
            if(!$enabled){
                if($base -ne $hash){throw "Disabled mismatch $scene"}
                "PASS $scene original restored" | Tee-Object -Append -FilePath "$d/cache.txt"
                continue
            }
            $stats=(Select-String -Path "$stem.log" -Pattern '^AUTOTEX ').Line
            "$scene $variant $stats" | Tee-Object -Append -FilePath "$d/cache.txt"
            $c=@{}
            foreach($m in [regex]::Matches($stats,'(\w+)=(\d+)')){$c[$m.Groups[1].Value]=[long]$m.Groups[2].Value}
            if($c.errors -ne 0 -or $c.skipped -ne 0 -or $c.restored -ne $c.draws){throw 'Auto texture state or cache error'}
            if($c.chunkKiB -ne $UploadKiB -or $c.steps -ne $c.uploads+$c.stripes -or $c.steps -gt $frame){
                throw 'Unexpected texture upload scheduling'
            }
            if($scene -eq 'menu'){
                if($base -ne $hash -or $c.draws -ne 0 -or $c.built -ne 0){throw 'Menu changed'}
            }elseif(!$c.deferred -or !$c.uploads -or $c.submitted -ne $c.completed -or $c.completed -ne ($c.hits+$c.built)){
                throw 'Background processing incomplete'
            }elseif($variant -eq 'cold'){
                if(!$c.draws -or !$c.built -or $c.built -ne $c.writes -or $hash -eq $base){throw 'No visible cached draw'}
                $cold=$hash
                $count=$c.hits+$c.built
            }else{
                $repairs=[int]($variant -eq 'repair')
                if($cold -ne $hash -or !$c.draws -or $c.hits -ne ($count-$repairs) -or
                   $c.built -ne $repairs -or $c.writes -ne $repairs -or $c.corrupt -ne $repairs){throw "Mismatch $scene $variant"}
            }
        }
    }finally{
        if($cache -cnotmatch '^/data/local/tmp/rd-quality-runtime-[a-f0-9]{32}/cache-(menu|oil|prison|burst)$'){throw 'unsafe cache path'}
        Invoke-RuntimeAdb shell "cd $cache && rm -f edge2-v1-*.rdtc edge2-v1-*.rdtc.tmp && cd .. && rmdir $cache"
    }
}
'PASS texture cache replay' | Tee-Object -Append -FilePath "$d/cache.txt"
& "$PSScriptRoot/cache-report.ps1" -Folder $d -Scenes $Scenes
