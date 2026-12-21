# Compile only for Android. The optional smoke test runs locally on Windows.
param([switch]$HostCheck)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location "$PSScriptRoot/../.."
try{
    . ./env.ps1
    $work='out/rd-vulkan'
    $null=New-Item -ItemType Directory -Force $work
    $src='tests/native/ray-query-check.cpp'
    $opts=@('-std=c++20','-O2','-Wall','-Wextra','-Werror')
    & "$llvm/clang++.exe" @opts --target=aarch64-linux-android29 -static-libstdc++ '-Wl,-z,max-page-size=16384' $src -lvulkan -o "$work/ray-query-check"
    $elf=& "$llvm/llvm-readelf.exe" -h -l -d "$work/ray-query-check"
    $loads=@($elf | Where-Object {$_ -match '^\s*LOAD\s'})
    if(!($elf -match 'Machine:\s+AArch64') -or !$loads.Count -or ($loads -notmatch '0x4000\s*$') -or
        !($elf -match 'libvulkan.so') -or ($loads -match 'RWE')){throw 'Invalid Vulkan probe ELF'}
    Write-Host 'PASS Android ARM64 probe linked to Vulkan, 16 KiB alignment'
    if($HostCheck){
        $bin='.tools/llvm-mingw-20261215-ucrt-x86_64/bin'
        $headers="$env:ANDROID_NDK_HOME/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include"
        @('LIBRARY vulkan-1.dll','EXPORTS','vkCreateInstance','vkDestroyInstance','vkEnumeratePhysicalDevices',
            'vkGetPhysicalDeviceProperties','vkEnumerateDeviceExtensionProperties','vkGetPhysicalDeviceFeatures2') |
            Set-Content "$work/vulkan.def" -Encoding ascii
        & "$llvm/llvm-dlltool.exe" -m i386:x86-64 -d "$work/vulkan.def" -l "$work/vulkan.a"
        # Only use the portable Vulkan declarations, never Android libc headers on Windows.
        foreach($name in 'vulkan','vk_video'){
            $null=New-Item -ItemType Directory -Force "$work/include/$name"
            Copy-Item "$headers/$name/*.h" "$work/include/$name" -Force
        }
        & "$bin/clang++.exe" @opts -static "-I$work/include" $src "$work/vulkan.a" -o "$work/ray-query-check.exe"
        & "$work/ray-query-check.exe"
    }
}finally{Pop-Location}
