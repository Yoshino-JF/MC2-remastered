# Private variant. Keep the exact short CPU and Rust archive, rebuild only the GLES/JNI host.
if(!$WindowCheck -or $Candidate -ne 'short' -or $tag -cnotmatch '^rd-window-[a-f0-9]{32}$'){throw 'Not a private short window'}
$origin='out/cache-lab-182878bae39f44ae98d8b9e57e6079b9'
$dir="$work/lib/arm64-v8a"
if((Get-FileHash "$origin/arm-lab.a").Hash -ne 'A26F637E6093B101045AE068389129CCAB54150FE67475A7E598F00682028F18' -or
   (Get-FileHash "$dir/libretro_cpu.so").Hash -ne '81BC6C1367AD21CCF0CE1E72B76AF68C0C00504EF54C042F4DDD3B9CA00B3D54'){throw 'Candidate inputs changed'}
$so="$dir/libretro_preview.so"
$arm=@('--target=aarch64-linux-android29','-Wl,-z,max-page-size=16384','-Wl,--exclude-libs,ALL','-Wl,--no-undefined','-static-libstdc++')
& "$llvm/clang++.exe" @arm -DRD_HUD_CONTROLS -DRD_WINDOW_INPUT_STATS -std=c++20 -O3 -Inative/rd -Inative/preview -fvisibility=hidden -fPIC -shared '-Wl,-soname,libretro_preview.so' native/preview/jni.cpp native/preview/renderer.cpp native/preview/audio.cpp -laaudio "$origin/arm-lab.a" "-L$dir" -lretro_cpu -llog -ldl -lm -lEGL -lGLESv2 -landroid -o $so
& "$llvm/llvm-strip.exe" --strip-unneeded $so
$elf=& "$llvm/llvm-readelf.exe" -h -l -d $so
$loads=@($elf -match '^\s*LOAD\s')
if(!($elf -match 'Machine:\s+AArch64') -or !$loads.Count -or ($loads -notmatch '0x4000\s*$') -or ($loads -match 'RWE') -or ($elf -match 'TEXTREL')){throw 'Unexpected controls ELF'}
$sym=& "$llvm/llvm-nm.exe" -D $so
if(!($sym -match ' T Java_local_retrodroid_lab_LiveMenu_runWindow$') -or !($sym -match ' U rd_bind_compare$')){throw 'Unexpected controls ABI'}
$sources+='tests/native/TrialFiles.java'
$sources+='tests/native/TrialOil.java'
$cleanup=@'
    @JavascriptInterface public synchronized boolean clearTrial(){
        if(Preview.pending!=null || !Preview.busy.compareAndSet(false,true))return false;
        try{
            boolean ok=TrialFiles.clear(owner.getCacheDir().toPath(),"TAG") &&
                owner.deleteSharedPreferences("TAG");
            android.util.Log.i("RDWindow","cleanup="+ok);
            return ok;
        }catch(java.io.IOException | RuntimeException failure){
            android.util.Log.i("RDWindow","cleanup=false");
            return false;
        }finally{Preview.busy.set(false);}
    }
'@
$bridge=$bridge.Replace('boolean showMenu(){','boolean showMenu(int enlarged){').Replace('new Intent(owner,LiveMenu.class)','new Intent(owner,LiveMenu.class).putExtra("enlarged",enlarged).putExtra("testOil",owner.getIntent().hasExtra("oilSeed"))')
$bridge=$bridge.Replace('if(p==null || Preview.busy.get())return false;', 'if(p==null || Preview.busy.get() || !TrialOil.prepare(owner))return false;')
$bridge=$bridge.Insert($bridge.LastIndexOf('}'),$cleanup.Replace('TAG',$tag))
$live=$live.Replace('String textureFile);','String textureFile,int enlarged);').Replace('mode.height,true,"");','mode.height,true,"",getIntent().getIntExtra("enlarged",0));')
$live=$live.Replace('private int held,peakFingers,dualFrames;', 'private int held,peakFingers,dualFrames; private TrialOil trialOil;')
$live=$live.Replace('payload=Preview.pending;', 'if(getIntent().getBooleanExtra("testOil",false))trialOil=new TrialOil(); payload=Preview.pending;')
$live=$live.Replace('long packet=input.pollFrame();','if(trialOil!=null)trialOil.frame(this,view,completed,session); long packet=input.pollFrame();')
$live=$live.Replace('long nextFrame(int completed,int drop,long swapNs){','long nextFrame(int completed,int drop,long swapNs,boolean weapon){input.weaponGesture(weapon);')
$live=$live.Replace('private TrialOil trialOil;', 'private TrialOil trialOil; private volatile int contactPeak;')
$live=$live.Replace('int a=e.getActionMasked(),','contactPeak=Math.max(contactPeak,e.getPointerCount()); int a=e.getActionMasked(),')
$live=$live.Replace('return " peakFingers="','return " contactPeak="+contactPeak+" weaponGestures="+input.weaponGestures()+" peakFingers="')
$live=$live.Replace('report=line;','report=line;android.util.Log.i("RDWindow",line.replace(''\n'','' ''));').Replace('report=log;','report=log;android.util.Log.i("RDWindow",log.replace(''\n'','' ''));')
foreach($marker in 'int enlarged);','getIntExtra("enlarged",0)','"RDWindow",line','"RDWindow",log','trialOil.frame','input.weaponGesture(','weaponGestures='){
    if(!$live.Contains($marker)){throw "Missing activity anchor $marker"}
}
if(!$bridge.Contains('showMenu(int enlarged)') -or !$bridge.Contains('putExtra("enlarged",enlarged)') -or !$bridge.Contains('TrialOil.prepare(owner)')){throw 'Check private bridge'}
[IO.File]::WriteAllText("$work/LiveMenu.java",$live)
[IO.File]::WriteAllText("$work/PreviewBridge.java",$bridge)
Write-Host "PASS private controls, disposable test files, CPU/ABI/ELF"
