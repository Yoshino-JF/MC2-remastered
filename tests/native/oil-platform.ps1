#requires -Version 7.0
# Desktop pbuffer only. No ADB and no writes to the seed. Run after build-preview.ps1.
param([ValidateSet('1218x560','2436x1120')][string]$Size='2436x1120',[switch]$Stairs,[switch]$Retry,
      [string]$Seed='out/rd-drop-7cb01a9375f34d969ccb1c0ec42e2f2e/oil-baseline-direct-profile',
      [switch]$TraceOil,[switch]$SecondFloor,[switch]$Office,[switch]$Rescue,[switch]$Drill,
      [ValidateNotNullOrEmpty()][string]$WalkwaySeed,
      [ValidateNotNullOrEmpty()][string]$RappelSeed,
      [ValidateNotNullOrEmpty()][string]$YardSeed,
      [ValidateNotNullOrEmpty()][string]$PierSeed,
      [ValidateNotNullOrEmpty()][string]$ConvoySeed,
      [ValidateNotNullOrEmpty()][string]$ApartmentSeed,
      [ValidateNotNullOrEmpty()][string]$ArchSeed,
      [ValidateNotNullOrEmpty()][string]$GarageSeed,
      [ValidateNotNullOrEmpty()][string]$PlazaSeed,
      [ValidateNotNullOrEmpty()][string]$MountedSeed,
      [ValidateNotNullOrEmpty()][string]$CampSeed,
      [ValidateNotNullOrEmpty()][string]$EmbassySeed,
      [ValidateNotNullOrEmpty()][string]$GardenSeed,
      [ValidateNotNullOrEmpty()][string]$AuditoriumSeed,
      [ValidateNotNullOrEmpty()][string]$OfficeSeed,
      [ValidateNotNullOrEmpty()][string]$FoyerSeed,
      [ValidateNotNullOrEmpty()][string]$EastSeed,
      [ValidateNotNullOrEmpty()][string]$ParkingSeed,
      [ValidateNotNullOrEmpty()][string]$VaultSeed)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../.."
$old=@{}
foreach($v in Get-ChildItem Env:RD_*){$old[$v.Name]=$v.Value}
$oldPath=$env:PATH
try {
    foreach($key in $old.Keys){[Environment]::SetEnvironmentVariable($key,$null)}
    . ./env.ps1
    $slots=@('1B408542B778725B01EEABC29141F2D4469BAEDFA83811EEAF0D685E1B361CCA',
             '28382E41C1DD21EC76F63DF8C50051C1FA4925AB8631BCF8E56FA21003947C6A',
             'CDC836B49A6BCC25C5A89D961C34D3D960C3C245FB087DE69B2B3ADE3F578793',
             '9108A904803864B43970E80467F7819503A56A61325729D8AC3F5A6380643E7D')
    $lateSeeds=@($WalkwaySeed,$RappelSeed,$YardSeed,$PierSeed,$ConvoySeed,$ApartmentSeed,$ArchSeed,$GarageSeed,$PlazaSeed,$MountedSeed,$CampSeed,$EmbassySeed,$GardenSeed,$AuditoriumSeed,$OfficeSeed,$FoyerSeed,$EastSeed,$ParkingSeed,$VaultSeed | Where-Object {$_})
    if($lateSeeds.Count -gt 1){throw 'Choose only one of WalkwaySeed, RappelSeed, YardSeed, PierSeed, ConvoySeed, ApartmentSeed, ArchSeed, GarageSeed, PlazaSeed, MountedSeed, CampSeed, EmbassySeed, GardenSeed, AuditoriumSeed, OfficeSeed, FoyerSeed, EastSeed, ParkingSeed or VaultSeed.'}
    if($lateSeeds.Count){
        if($Stairs -or $Retry -or $SecondFloor -or $Office -or $Rescue -or $Drill -or $PSBoundParameters.ContainsKey('Seed')){
            throw 'Use earlier routes in a separate invocation.'
        }
        $Seed=$lateSeeds[0]
        $slots=@('65C52B50EAAD3F8C20604A1DE0BE1AF7B17B71113C74989E7DDFC834EC344408',
                 '9F48C4F7DEE39DD4CBE6AF717788768C5378B4F9E89F0688C0764A8BB3E02B7B',
                 '3686FC51E2D9FB6524798BC4BDCAF6FF9ADEC9DD69090B0C8A542759E658B547',
                 'FEC12EFFDD0DBCC190B3D61039E56AAE236E6FA2211B8DCF329636416F01D9CF')
        if($RappelSeed -or $YardSeed){
            $slots[2]='E39E0818B9EF4F126820703B35087A8B7D336CBED62F48B4A822DFB26EBFEB90'
        }
        if($YardSeed -or $PierSeed){
            $slots[0]='3396DFDFC2612BA80E59B2156FC1FFEDD1378EF9B71AC5E13B534919BF25771B'
            $slots[3]='AE87EEF455A29B69517E576BD1B18C5B4DF959ECB9443063989CC1E8CCAAD2D8'
        }
        if($PierSeed -or $ConvoySeed){
            $slots[1]='B7C5FC5B4AED184DBA2AF67CC3C130BA7F3C3EA1C09ECBE61F0F3CB61999768C'
            $slots[2]='6901DCC96C9C7281F598B7AC995B9307D87DDA5CC80B2225D2EA229C7BC661A9'
        }
        if($ConvoySeed -or $ApartmentSeed){
            $slots[0]='D7AE25DA8408C21FD80AB68684F0C5025F7A8BE7501178C6A542D2BA5B275EDC'
            $slots[3]='6F6251AC132270C633FC102FF7EC78883F39FAEB5888D44467725FAF7F6169EE'
        }
        if($ApartmentSeed -or $ArchSeed){
            $slots[1]='CEF62F1710639D043633ED0778FCF4B75DF54B3BD0CF7ECCA13861452F0A6585'
            $slots[2]='4EF2425F74DD36A1FE536905F026414D2C39F144725AC7DEF18391637770E1E2'
            $slots[3]='6AE0D4EB682158CC186F1C5A0656FA54B4BF9B2B4647D91D8F79A81BFF36F563'
        }
        if($ArchSeed -or $GarageSeed){
            $slots[0]='2CD7A0B147DB984256D8CB812C7C20278A697C4517D771B9B63CFFA76AEF08BF'
            $slots[1]='038CE5FE45EA702294A0137523498B9029DAB7526B1040509FDDE34A353EC40B'
        }
        if($GarageSeed){
            $slots[0]='AAF287855D1A7F73346F98C674EA74FB057F784DB1653A4ED9F263E40F8E7BB9'
            $slots[2]='CB413EBD684DC615FD632034A0C62440C095C99AE53C4EDCAC87ADE0791FCAED'
            $slots[3]='295F477F955204F7E6BDBC421EBB02F6E4BDCF7AEB1EE5CF7AE5ADDD3680AC97'
        }
        if($PlazaSeed){
            $slots=@('EB8B5A861A66537268F28DDC1D0F36C435FB53E65D721B8C9682F5C6DD44ABE1',
                     '13A2E371E3F186D48EBB88489A7B6BA8E27017E0F0B8B24D509DCA7F1AB42209',
                     'EDB3F11C1EF2B2E10C36A9F9D229241DBEE2E3A14503B972D00AC3876A7231EB',
                     '3A65FC3B0CDC781DBBEF190CE70E406FE3E673FC1CE6890F6624840342B58094')
        }
        if($MountedSeed){
            $slots=@('3DB8B179EBBCC124EFA57EAC6C801824E146BED036DEB79CCE2F9A484D83D8B0',
                     'DC9E8FF1173F1F8EF434108D7D25487A778EC38CCE7F63B6A81268CE2EAFC182',
                     '62A3AF0A64637CA3D59DF36A6440B4D1FED9419FA96E8EE1BE57E84B94F14129',
                     '3A65FC3B0CDC781DBBEF190CE70E406FE3E673FC1CE6890F6624840342B58094')
        }
        if($CampSeed){
            $slots=@('35C4F0DF697F6D8C1E338BEB777E46FC9315819DB5B7AD7789C93F6B0FA0A411',
                     '31721131ABA0580AA92D6B409BF99028E5F0866B6CF9D829E8DDAC402DA9329B',
                     'F94A9A427D4172341198DC13C529B7376A58BFCEC28F340DC01467ECF9BA0D87',
                     '8FA4B83FD10CAADC0D8AEBC69EFC154F251B5EE75DCAD46B1A59FD9C75424F5E')
        }
        if($VaultSeed){
            $slots=@('8CBD0824422FD5AAB47D2467022C2A882D286C80C1E31E45111147AEA10660AE',
                     'A9D46CEE674F0149A51D6114D7EDC3967598A9E89DC15627150A242A86602E70',
                     'C1354F41341CB2208AE895102B23F6C7A5283DA85DA5446A09D866C9D528DFF9',
                     '64FC56C23CBDD5141E8A8C0E8154C2457C862B4A89EB09BC17877CC663A977B7')
        }
        if($ParkingSeed){
            $slots=@('8CBD0824422FD5AAB47D2467022C2A882D286C80C1E31E45111147AEA10660AE',
                     '9D46B743B6AE0238DFB84A08BFFE802365079C9EBB341F02B5260CD92FE660BD',
                     '89A6EAB6EDF5BFE7CF88D648EB7E455B967CA524F5E2611F3121F79BBF9625EB',
                     '35F04DDF83653151A746F3FC70508765BF6CD5FB2B9056A3F36A4404A12AA8E4')
        }
        if($EastSeed){
            $slots=@('4AEDBBAC173A92D669F6FCB7C01236D3F81591581F17BF14A6DC9E00F507ED01',
                     '9D46B743B6AE0238DFB84A08BFFE802365079C9EBB341F02B5260CD92FE660BD',
                     '89A6EAB6EDF5BFE7CF88D648EB7E455B967CA524F5E2611F3121F79BBF9625EB',
                     'A7778A3CC148932F831CA9EA7E1E1D7EAD7E64DFF4137A2062DAE9C5466B0B71')
        }
        if($FoyerSeed){
            $slots=@('4AEDBBAC173A92D669F6FCB7C01236D3F81591581F17BF14A6DC9E00F507ED01',
                     'CC1D32E2E51B56301453FAD5026B9513051F29D297E6BCBF55E419FAAA64279E',
                     'A3A5CBC45A03734044E79DB303BFE3F0577326B524CB6A044A1860038B35C6E2',
                     'A7778A3CC148932F831CA9EA7E1E1D7EAD7E64DFF4137A2062DAE9C5466B0B71')
        }
        if($OfficeSeed){
            $slots=@('CE69FB76D15F33008A960F8D78C09B5F6A4F13ACCC61FEFCCA2F1B374E71A4E3',
                     'CC1D32E2E51B56301453FAD5026B9513051F29D297E6BCBF55E419FAAA64279E',
                     'A3A5CBC45A03734044E79DB303BFE3F0577326B524CB6A044A1860038B35C6E2',
                     'A7778A3CC148932F831CA9EA7E1E1D7EAD7E64DFF4137A2062DAE9C5466B0B71')
        }
        if($AuditoriumSeed){
            $slots=@('CE69FB76D15F33008A960F8D78C09B5F6A4F13ACCC61FEFCCA2F1B374E71A4E3',
                     'CC1D32E2E51B56301453FAD5026B9513051F29D297E6BCBF55E419FAAA64279E',
                     'A3518B736381E30D0B14E5DF49371D1681D787F0A3870DAEEA8311A79CF526C7',
                     'CFD9AAD30C56D26A911CADAD2F6B0186F0EDAD4E85F1841127BABCCC697601C5')
        }
        if($GardenSeed){
            $slots=@('CE69FB76D15F33008A960F8D78C09B5F6A4F13ACCC61FEFCCA2F1B374E71A4E3',
                     '3412DEB797995D0C20BEAE3B4A1D88D167CF6F4B5CB0819745EB5B7D74B85728',
                     'A3518B736381E30D0B14E5DF49371D1681D787F0A3870DAEEA8311A79CF526C7',
                     'CFD9AAD30C56D26A911CADAD2F6B0186F0EDAD4E85F1841127BABCCC697601C5')
        }
        if($EmbassySeed){
            $slots=@('25BDA719D41C63BE5BA33E46CC9E4F5948103EB7A0A394E031D6B1E0DB4FA5BC',
                     '3412DEB797995D0C20BEAE3B4A1D88D167CF6F4B5CB0819745EB5B7D74B85728',
                     '28AA2E720A3B2C97918068FDB7AFF49F94774043D4A3505C8CB8AE92106A058D',
                     'D92AB27CD94942E9C5EB6E692B90204D1307DC856B619898BF0808B20D9CAB98')
        }
    }
    foreach($i in 0..3){
        if((Get-FileHash -LiteralPath "$Seed/slot$i").Hash -ne $slots[$i]){throw "Wrong replay seed slot$i"}
    }
    if((Get-FileHash out/rd-lab/game.so).Hash -ne 'A3A29A431EDCB77400CB97C5024F2CC4773714279C47351C299E0A4249AB920C'){throw 'Unexpected guest version'}
    $bin = "$pwd/.tools/llvm-mingw-20261215-ucrt-x86_64/bin"
    $angle = Get-ChildItem "$env:LOCALAPPDATA/Programs/Microsoft VS Code/*/libEGL.dll" | Where-Object { Test-Path "$($_.DirectoryName)/libGLESv2.dll" } | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty DirectoryName
    $env:PATH="$bin;$angle;$env:PATH"
    $base='out/rd-preview'
    if(!$angle){throw 'Missing ANGLE'}
    $env:RD_TEST_SIZE=$Size
    $env:RD_RATE_TEST='60'
    $env:RD_PAD_PRESET='3'
    $env:RD_TRACE_AUDIO='1'
    $w='out/rd-pad-'+[guid]::NewGuid().ToString('N')
    New-Item -ItemType Directory $w|Out-Null;Write-Host "Work $w"
    $libs = @('src/dynarmic/libdynarmic.a','externals/mcl/src/libmcl.a','externals/fmt/libfmt.a','externals/zydis/libZydis.a','externals/zydis/zycore/libZycore.a') | ForEach-Object { "out/dyn-host/$_" }
    $preview="$base/libpreview.a"
    if($TraceOil){
        # Keep desktop-only position sampling out of the shared preview and Android builds.
        Copy-Item out/rd-preview/src $w -Recurse
        Copy-Item out/rd-preview/ranges.tsv $w
        Copy-Item tests/native/oil-nav.rs "$w/src/oil_nav.rs"
        Add-Content "$w/src/lib.rs" 'mod oil_nav;'
        $path=(Resolve-Path "$w/src/screen.rs").Path
        $code=[IO.File]::ReadAllText($path);$anchor='let mut packet=0u64;'
        if($code.Split($anchor).Count -ne 2){throw 'Expected exactly one input hook in preview screen.rs'}
        [IO.File]::WriteAllText($path,$code.Replace($anchor,'if let Some(g)=gameplay {crate::oil_nav::sample(&e,frame,g);} '+$anchor))
        & .tools/rust/bin/rustc.exe --edition=2021 --crate-name preview --crate-type=staticlib --target x86_64-pc-windows-gnu -C panic=abort -C opt-level=2 "$w/src/lib.rs" -o "$w/libpreview.a"
        $preview="$w/libpreview.a"
    }
    & "$bin/clang++.exe" -std=c++20 -O3 -static -DRD_HUD_CONTROLS -DRD_HUD_PROBE -Inative/rd "-I$base/include" tests/native/frame.cpp native/preview/renderer.cpp native/preview/audio.cpp $preview out/dyn-host/rd.o @libs "$base/libEGL.a" "$base/libGLESv2.a" -luser32 -lws2_32 -luserenv -lbcrypt -lntdll -ldbghelp -lsynchronization -o "$w/run.exe"
    function Invoke-OilPlatformReplay([string]$name,[int]$limit,[string]$source,[string]$contacts){
        $env:RD_HUD_GESTURES=$contacts
        $env:RD_TEST_PROFILE=(New-Item -ItemType Directory "$w/$name-profile").FullName
        foreach($i in 0..3){Copy-Item -LiteralPath "$source/slot$i" -Destination $env:RD_TEST_PROFILE}
        $log="$w/$name.log"
        try{
            & "$w/run.exe" out/rd-lab/game.so "$base/sample.bin" $limit "$w/$name.bin" 155 4 *> $log
            if(!(Select-String -Quiet -Path $log -Pattern "^PASS GLES2 frames=$limit ")){throw "Incomplete $name"}
        }catch{Get-Content $log -Tail 10;throw}
        Write-Host "Completed $name $limit frames"
    }
    if($lateSeeds.Count){
        $scriptPath=if($ConvoySeed -or $ApartmentSeed -or $ArchSeed -or $GarageSeed -or $PlazaSeed -or $MountedSeed -or $CampSeed -or $EmbassySeed -or $GardenSeed -or $AuditoriumSeed -or $OfficeSeed -or $FoyerSeed -or $EastSeed -or $ParkingSeed -or $VaultSeed){'tests/native/convoy.py'}elseif($PierSeed){'tests/native/oil-dock.py'}else{'tests/native/oil-walkway.py'}
        function Invoke-WalkwayReplay([string]$name,[int]$limit,[string]$source){
            $route=py -B $scriptPath $name
            Invoke-OilPlatformReplay $name $limit $source $route
            py -B $scriptPath $name "$w/$name.log" --profiles $source "$w/$name-profile"
        }
        if($VaultSeed){
            Invoke-WalkwayReplay embassy-vault-pass 16050 $Seed
            Invoke-WalkwayReplay embassy-corridor 2050 "$w/embassy-vault-pass-profile"
            return
        }
        if($ParkingSeed){
            Invoke-WalkwayReplay embassy-inner-retry 7360 $Seed
            Invoke-WalkwayReplay embassy-inner-pass 15580 $Seed
            # Keep only generation 61 from the elevator's two consecutive writes.
            $middle=(New-Item -ItemType Directory "$w/prelift-profile").FullName
            foreach($i in 0..3){
                $from=if($i -eq 1){"$w/embassy-inner-pass-profile"}else{$Seed}
                Copy-Item -LiteralPath "$from/slot$i" -Destination $middle
            }
            Invoke-WalkwayReplay embassy-lift 2020 $middle
            Invoke-WalkwayReplay embassy-vault-retry 10830 "$w/embassy-inner-pass-profile"
            return
        }
        if($EastSeed){
            Invoke-WalkwayReplay embassy-guard 13280 $Seed
            Invoke-WalkwayReplay embassy-palm-retry 5140 "$w/embassy-guard-profile"
            Invoke-WalkwayReplay embassy-parking-rush 7930 "$w/embassy-guard-profile"
            Invoke-WalkwayReplay embassy-parking-pass 11230 "$w/embassy-guard-profile"
            return
        }
        if($FoyerSeed){
            Invoke-WalkwayReplay embassy-escort 11250 $Seed
            Invoke-WalkwayReplay embassy-east 9690 "$w/embassy-escort-profile"
            Invoke-WalkwayReplay embassy-azimi-retry 4820 "$w/embassy-east-profile"
            Invoke-WalkwayReplay embassy-azimi-flank 6930 "$w/embassy-east-profile"
            return
        }
        if($OfficeSeed){
            Invoke-WalkwayReplay embassy-arches 10020 $Seed
            Invoke-WalkwayReplay embassy-foyer-retry 5140 "$w/embassy-arches-profile"
            Invoke-WalkwayReplay embassy-foyer-cover 10060 "$w/embassy-arches-profile"
            return
        }
        if($AuditoriumSeed){
            Invoke-WalkwayReplay embassy-balcony 10210 $Seed
            # Rebuild the intermediate journal with just the first of two writes.
            $middle=(New-Item -ItemType Directory "$w/split-profile").FullName
            foreach($i in 0..3){
                $from=if($i -eq 2){"$w/embassy-balcony-profile"}else{$Seed}
                Copy-Item -LiteralPath "$from/slot$i" -Destination $middle
            }
            Invoke-WalkwayReplay embassy-middle 2180 $middle
            Invoke-WalkwayReplay embassy-terrace 10780 "$w/embassy-balcony-profile"
            return
        }
        if($GardenSeed){
            Invoke-WalkwayReplay embassy-garden-retry 8940 $Seed
            Invoke-WalkwayReplay embassy-garden-pass 17135 $Seed
            Invoke-WalkwayReplay embassy-hall-entry 5350 "$w/embassy-garden-pass-profile"
            return
        }
        if($EmbassySeed){
            Invoke-WalkwayReplay embassy-cold 2570 $Seed
            Invoke-WalkwayReplay embassy-delay 5450 $Seed
            Invoke-WalkwayReplay embassy-rescue 12470 $Seed
            Invoke-WalkwayReplay embassy-retry 5400 "$w/embassy-rescue-profile"
            Invoke-WalkwayReplay embassy-hall 5010 "$w/embassy-rescue-profile"
            Invoke-WalkwayReplay embassy-west-retry 5520 "$w/embassy-hall-profile"
            Invoke-WalkwayReplay embassy-hostage-retry 5210 "$w/embassy-hall-profile"
            Invoke-WalkwayReplay embassy-courtyard 11770 "$w/embassy-hall-profile"
            Invoke-WalkwayReplay embassy-court-cold 2630 "$w/embassy-courtyard-profile"
            return
        }
        if($CampSeed){
            Invoke-WalkwayReplay camp-retry 4560 $Seed
            Invoke-WalkwayReplay camp-loss 6260 $Seed
            Invoke-WalkwayReplay camp-exit-loss 7170 $Seed
            Invoke-WalkwayReplay camp-pass 8580 $Seed
            Invoke-WalkwayReplay bridge-retry 5850 "$w/camp-pass-profile"
            Invoke-WalkwayReplay bridge-next 9040 "$w/camp-pass-profile"
            Invoke-WalkwayReplay embassy-cold 2570 "$w/bridge-next-profile"
            return
        }
        if($MountedSeed){
            Invoke-WalkwayReplay bend-retry 4880 $Seed
            Invoke-WalkwayReplay ridge 4290 $Seed
            Invoke-WalkwayReplay ridge-cold 2510 "$w/ridge-profile"
            Invoke-WalkwayReplay village-retry 5060 "$w/ridge-profile"
            Invoke-WalkwayReplay village-exit 4630 "$w/ridge-profile"
            Invoke-WalkwayReplay alley-retry 5140 "$w/village-exit-profile"
            Invoke-WalkwayReplay alley-clear 3800 "$w/village-exit-profile"
            Invoke-WalkwayReplay crossroad-loss 4580 "$w/village-exit-profile"
            Invoke-WalkwayReplay downhill 5350 "$w/village-exit-profile"
            Invoke-WalkwayReplay pickup-loss 6050 "$w/village-exit-profile"
            Invoke-WalkwayReplay pickup-clear 6080 "$w/village-exit-profile"
            Invoke-WalkwayReplay helicopter-pass 4900 "$w/pickup-clear-profile"
            Invoke-WalkwayReplay camp-retry 4560 "$w/helicopter-pass-profile"
            return
        }
        if($PlazaSeed){
            Invoke-WalkwayReplay plaza-truck 18540 $Seed
            Invoke-WalkwayReplay plaza-retry 19700 $Seed
            Invoke-WalkwayReplay plaza-win 23250 $Seed
            Invoke-WalkwayReplay mounted-cold 3400 "$w/plaza-win-profile"
            Invoke-WalkwayReplay mounted-fire 2730 "$w/plaza-win-profile"
            Invoke-WalkwayReplay mounted-retry 4220 "$w/plaza-win-profile"
            return
        }
        if($GarageSeed){
            Invoke-WalkwayReplay roadblock 14360 $Seed
            Invoke-WalkwayReplay gate-cold 2750 "$w/roadblock-profile"
            Invoke-WalkwayReplay gate-retry 5820 "$w/roadblock-profile"
            Invoke-WalkwayReplay gate-truck 6650 "$w/roadblock-profile"
            Invoke-WalkwayReplay cross-gate 6860 "$w/roadblock-profile"
            Invoke-WalkwayReplay street-cold 2750 "$w/cross-gate-profile"
            Invoke-WalkwayReplay bus-stop 3180 "$w/cross-gate-profile"
            Invoke-WalkwayReplay ambush-truck 7980 "$w/bus-stop-profile"
            Invoke-WalkwayReplay ambush-retry 7750 "$w/bus-stop-profile"
            Invoke-WalkwayReplay clear-ambush 8870 "$w/bus-stop-profile"
            Invoke-WalkwayReplay palm-cold 2750 "$w/clear-ambush-profile"
            Invoke-WalkwayReplay palm-retry 4900 "$w/clear-ambush-profile"
            Invoke-WalkwayReplay tunnel 7840 "$w/clear-ambush-profile"
            Invoke-WalkwayReplay square-cold 2750 "$w/tunnel-profile"
            return
        }
        if($ArchSeed){
            Invoke-WalkwayReplay arcade-retry 6120 $Seed
            Invoke-WalkwayReplay arches 15300 $Seed
            Invoke-WalkwayReplay rail-cold 2750 "$w/arches-profile"
            Invoke-WalkwayReplay tank-retry 5280 "$w/arches-profile"
            Invoke-WalkwayReplay garage 11540 "$w/arches-profile"
            Invoke-WalkwayReplay garage-cold 2750 "$w/garage-profile"
            return
        }
        if($ApartmentSeed){
            Invoke-WalkwayReplay bridge 11435 $Seed
            Invoke-WalkwayReplay balcony-retry 7280 "$w/bridge-profile"
            Invoke-WalkwayReplay pilot 11086 "$w/bridge-profile"
            Invoke-WalkwayReplay supply 3100 "$w/pilot-profile"
            return
        }
        if($ConvoySeed){
            Invoke-WalkwayReplay retry 14000 $Seed
            Invoke-WalkwayReplay lost 12600 $Seed
            Invoke-WalkwayReplay truck-retry 14400 $Seed
            Invoke-WalkwayReplay escort 11900 $Seed
            Invoke-WalkwayReplay rooftops 19150 $Seed
            Invoke-WalkwayReplay hall-retry 5630 "$w/rooftops-profile"
            Invoke-WalkwayReplay clear-road 6500 "$w/rooftops-profile"
            Invoke-WalkwayReplay red-door 3620 "$w/clear-road-profile"
            return
        }
        if($PierSeed){
            Invoke-WalkwayReplay dock 24450 $Seed
            Invoke-WalkwayReplay cross 32000 $Seed
            Invoke-WalkwayReplay cold-win 5800 "$w/dock-profile"
            Invoke-WalkwayReplay cold-cross 5800 "$w/cross-profile"
            if((Get-FileHash "$w/cold-win.bin").Hash -ne (Get-FileHash "$w/cold-cross.bin").Hash){
                throw 'Cold resumes produced different final images'
            }
            Write-Host 'PASS matching convoy cold resume images'
            return
        }
        if($YardSeed){
            Invoke-WalkwayReplay lobby 7230 $Seed
            Invoke-WalkwayReplay pier 15320 "$w/lobby-profile"
            Invoke-WalkwayReplay pier-load 2700 "$w/pier-profile"
            Invoke-WalkwayReplay miss-door 13700 "$w/lobby-profile"
            return
        }
        if($RappelSeed){
            Invoke-WalkwayReplay kitchen 23670 $Seed
            Invoke-WalkwayReplay rejoin 5930 "$w/kitchen-profile"
            Invoke-WalkwayReplay yard-load 2590 "$w/rejoin-profile"
            Invoke-WalkwayReplay gate 24980 $Seed
            Invoke-WalkwayReplay retry-gate 11810 "$w/kitchen-profile"
            return
        }
        Invoke-WalkwayReplay rail 11910 $Seed
        Invoke-WalkwayReplay miss 13560 $Seed
        Invoke-WalkwayReplay rappel 8330 "$w/rail-profile"
        return
    }
    javac --release 17 -encoding UTF-8 -d $w native/preview/MenuInput.java tests/native/OilContacts.java
    # Normal camera turn and burst. The original scripts must take the player onto the platform.
    Invoke-OilPlatformReplay hit 6000 $Seed '4050,0,2,510,230;4052,0,3,515,226;4054,0,3,521,222;4056,0,3,526,218;4058,0,3,531,214;4060,0,3,537,210;4062,0,1,542,206;4120,1,2,642,345;4154,1,1,642,345;'
    if(!(Select-String -Path "$w/hit.log" -Pattern '^SAVE app/CheckPoint.bin bytes=246 ' -Quiet)){throw 'Did not reach platform'}
    foreach($name in 'switch','walk','stand'){
        $contacts=java -cp $w local.retrodroid.lab.OilContacts $name
        Invoke-OilPlatformReplay $name 2830 "$w/hit-profile" $contacts
    }
    py -B tests/native/oil-platform.py $w $Size
    if($Stairs){
        $route=py -B tests/native/oil-stairs.py --events
        Invoke-OilPlatformReplay stairs 6600 "$w/hit-profile" $route
        py -B tests/native/oil-stairs.py "$w/stairs.log"
    }
    if($Retry){
        $route=py -B tests/native/oil-stairs.py --retry --events
        Invoke-OilPlatformReplay retry 14600 "$w/hit-profile" $route
        py -B tests/native/oil-stairs.py --retry "$w/retry.log"
    }
    if($SecondFloor -or $Office -or $Rescue -or $Drill){
        $route=py -B tests/native/oil-stairs.py --second --events
        Invoke-OilPlatformReplay second 16380 "$w/hit-profile" $route
        py -B tests/native/oil-stairs.py --second "$w/second.log"
        # A nonempty stream disables default gestures. No contact within the test window.
        Invoke-OilPlatformReplay reload 3100 "$w/second-profile" '3500,0,2,400,220;3506,0,1,400,220;'
        py -B tests/native/oil-stairs.py --reload "$w/reload.log"
    }
    if($Office -or $Rescue -or $Drill){
        $route=py -B tests/native/oil-office.py --events
        Invoke-OilPlatformReplay office 19440 "$w/second-profile" $route
        py -B tests/native/oil-office.py "$w/office.log"
        $route=py -B tests/native/oil-office.py --cold --events
        Invoke-OilPlatformReplay officeCold 3040 "$w/office-profile" $route
        py -B tests/native/oil-office.py --cold "$w/officeCold.log"
    }
    if($Rescue -or $Drill){
        $route=py -B tests/native/oil-rescue.py rescue
        Invoke-OilPlatformReplay rescue 10350 "$w/office-profile" $route
        py -B tests/native/oil-rescue.py rescue "$w/rescue.log" --profiles "$w/office-profile" "$w/rescue-profile"
        $route=py -B tests/native/oil-rescue.py cold
        Invoke-OilPlatformReplay rescueCold 3100 "$w/rescue-profile" $route
        py -B tests/native/oil-rescue.py cold "$w/rescueCold.log" --profiles "$w/rescue-profile" "$w/rescueCold-profile"
        $route=py -B tests/native/oil-rescue.py retry
        Invoke-OilPlatformReplay rescueRetry 10950 "$w/office-profile" $route
        py -B tests/native/oil-rescue.py retry "$w/rescueRetry.log" --profiles "$w/office-profile" "$w/rescueRetry-profile"
    }
    if($Drill){
        function Invoke-DrillReplay([string]$name,[int]$limit,[string]$source){
            $route=py -B tests/native/oil-drill.py $name
            Invoke-OilPlatformReplay $name $limit $source $route
            py -B tests/native/oil-drill.py $name "$w/$name.log" --profiles $source "$w/$name-profile"
        }
        Invoke-DrillReplay turret 5670 "$w/rescue-profile"
        Invoke-DrillReplay drill 13940 "$w/turret-profile"
        Invoke-DrillReplay fourth 2730 "$w/drill-profile"
        # Reconstruct the journal after the first of two writes at the level transition.
        $between=(New-Item -ItemType Directory "$w/between-seed").FullName
        Copy-Item -LiteralPath "$w/drill-profile/slot0" -Destination $between
        foreach($i in 1..3){Copy-Item -LiteralPath "$w/turret-profile/slot$i" -Destination $between}
        Invoke-DrillReplay between 2730 $between
    }
} finally {
    foreach($v in Get-ChildItem Env:RD_*){[Environment]::SetEnvironmentVariable($v.Name,$null)}
    foreach($key in $old.Keys){[Environment]::SetEnvironmentVariable($key,$old[$key])}
    $env:PATH=$oldPath
    Pop-Location
}
