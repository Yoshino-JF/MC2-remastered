# Called by transition.ps1 only. Compile a private replacement object, linked
# before libdynarmic.a. Never change the shared source, archive or Android build.
param([string]$Work,[string]$Bin)
$ErrorActionPreference='Stop'
$src='out/dyn-src/src/dynarmic/backend/x64/a32_interface.cpp'
$source=[IO.File]::ReadAllText((Resolve-Path $src))
function Edit-JitProbeSource([string]$before,[string]$after) {
    if(([regex]::Matches($script:source,[regex]::Escape($before))).Count -ne 1){
        throw "Unexpected A32 interface marker $before"
    }
    $script:source=$script:source.Replace($before,$after)
}
Edit-JitProbeSource 'HaltReason Run() {' @'
HaltReason Run() {
        jitlab::trace.warm([this](jitlab::U key) {
            const IR::LocationDescriptor descriptor{key};
            const A32::LocationDescriptor loc{descriptor};
            if(loc.UniqueHash()!=key || (key & (1ull<<34)) || (loc.PC() & (loc.TFlag()?1u:3u)) ||
               !conf.callbacks->MemoryReadCode(loc.PC() & ~3u))std::abort();
            GetBasicBlock(descriptor);
        });
'@
Edit-JitProbeSource 'auto block = emitter.GetBasicBlock(descriptor);' @'
auto& stats=jitlab::trace.step;
        ++stats.lookups;
        auto block = emitter.GetBasicBlock(descriptor);
        if(block)++stats.hits;
'@
Edit-JitProbeSource 'block_of_code.ClearCache();' 'auto t0=jitlab::now(); block_of_code.ClearCache();'
Edit-JitProbeSource 'emitter.ClearCache();' 'emitter.ClearCache(); ++jitlab::trace.step.clears; jitlab::trace.step.evictNs+=jitlab::now()-t0;'
Edit-JitProbeSource 'IR::Block ir_block = A32::Translate' 'auto t0=jitlab::now(); IR::Block ir_block = A32::Translate'
Edit-JitProbeSource 'return emitter.Emit(ir_block);' @'
auto compiled=emitter.Emit(ir_block);
        jitlab::trace.record(descriptor.Value(),jitlab::now()-t0,compiled.size);
        return compiled;
'@
[IO.File]::WriteAllText("$pwd/$Work/interface.cpp",('#include "jit-probe.h"'+[char]10+$source))
$rule=Select-String -Path out/dyn-host/build.ninja -Pattern '^build [^ ]*/a32_interface.cpp.obj:' -Context 0,4
$lines=$rule.Context.PostContext
$includes=(($lines|Where-Object {$_ -match '^  INCLUDES ='}) -replace '^  INCLUDES = ','') -split ' '
$defines=(($lines|Where-Object {$_ -match '^  DEFINES ='}) -replace '^  DEFINES = ','') -split ' '
if(!$includes -or !$defines){throw 'Missing Dynarmic build options'}
& "$Bin/clang++.exe" -std=c++20 -O3 -DNDEBUG -fbracket-depth=1024 -include vector -include array -include cstdint -include algorithm -include string -include limits @includes @defines -Itests/native -c "$Work/interface.cpp" -o "$Work/interface.o"
if($LASTEXITCODE){throw 'JIT profile build failed'}
& "$Bin/clang++.exe" -std=c++20 -O3 -fvisibility=hidden -DRD_TRACE_JIT -Inative/rd @includes -c native/rd/cpu.cpp -o "$Work/cpu.o"
if($LASTEXITCODE){throw 'JIT CPU build failed'}
