#requires -Version 7.0
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
. "$PSScriptRoot\env.ps1"
Push-Location $PSScriptRoot
try {
    $runtime = '.tools\reference\mc2-runtime'
    $rev = git -C $runtime rev-parse --short=7 HEAD
    if ($rev -ne '0967140' -or (git -C $runtime status --porcelain -- web)) { throw 'Unexpected runtime version or modified web sources' }
    $null = New-Item -ItemType Directory -Force out
    $work = (New-Item -ItemType Directory -Path ("out\build-" + [guid]::NewGuid().ToString('N'))).FullName
    $null = New-Item -ItemType Directory "$work\assets","$work\classes","$work\dex"
    # Package only the upstream runtime. Files selected by the user remain separate.
    $scripts = 'config.js','controls.js','gl.js','local-game.js','main.js','mc2engine.wasm','network.js','prompts.js','saves.js','sw.js','worker.js'
    foreach ($file in $scripts) { Copy-Item -LiteralPath "$runtime\web\$file" -Destination "$work\assets" }
    $html = (Get-Content "$runtime\web\index.html" -Raw) -replace '<link [^>]+>', '' -replace '<a href="https://github.com/[^<]+</a>', ''
    $html = $html.Replace('Bring your game files','黑色飞马 · 本地启动器').Replace('Game APK','安装包 · APK').Replace('Game data ZIP','数据包 · ZIP').Replace('Start Modern Combat 2','启动游戏').Replace('Use different files','重新选择文件').Replace('Checking saved game files…','正在检查本地文件…')
    $html = $html.Replace('</head>', '<style>#setup{max-height:88vh;overflow:auto;box-sizing:border-box;border-radius:12px;padding:16px;gap:10px}#setup strong{font-size:18px;color:#fff}#start{background:#d7ed9e;border:none;color:#152713;font-weight:bold;border-radius:6px}#game-file-status{line-height:1.45}#screen{width:min(100vw,166.66667vh);height:auto}</style></head>')
    Set-Content "$work\assets\index.html" $html -Encoding utf8NoBOM
    $js = Get-Content "$work\assets\main.js" -Raw
    $js = $js.Replace('Your game files are saved in this browser. Press Start to play.','已保存上次导入的数据，可直接启动。').Replace('Select your APK and game data ZIP. Files stay in this browser and can be reused on this address.','首次使用请选择 1.0.5 的两个文件。仅在本机读取，无需安装旧版。').Replace('Select both files to replace the saved game, or leave both empty to keep it.','重新选择两个文件，或留空继续使用原数据。').Replace('Select both the APK and game data ZIP','请同时选择 APK 和 ZIP。').Replace('Select your APK and game data ZIP to start','请先选择 APK 和 ZIP。').Replace('Start Modern Combat 2','启动游戏').Replace('Preparing game files…','正在导入…').Replace('Booting engine…','正在启动…').Replace('Local storage requires a secure connection and service worker support','系统 WebView 未能启用本地缓存，请检查 WebView 版本。')
    Set-Content "$work\assets\main.js" $js -Encoding utf8NoBOM
    node .\stage.mjs "$work\assets"
    .\native\build-engine.ps1 -Work $work
    $sources = @(Get-ChildItem -File app\*.java | ForEach-Object FullName)
    javac '-J-Duser.language=en' --release 17 -encoding UTF-8 -classpath $androidJar -d "$work\classes" @sources
    jar --create --file "$work\runner.jar" -C "$work\classes" .
    & "$buildTools\d8.bat" --min-api 29 --lib $androidJar --output "$work\dex" "$work\runner.jar"
    & "$buildTools\aapt2.exe" link -I $androidJar --manifest app\AndroidManifest.xml -A "$work\assets" -o "$work\base.apk"
    jar --update --file "$work\base.apk" -C "$work\dex" classes.dex
    & "$buildTools\zipalign.exe" -P 16 4 "$work\base.apk" "$work\aligned.apk"
    $ks = "$PSScriptRoot\.tools\runner-debug.jks"
    if (!(Test-Path $ks)) {
        keytool -genkeypair -keystore $ks -storepass android -keypass android -alias androiddebugkey -dname "CN=MC2 Local Debug" -keyalg RSA -keysize 3072 -validity 3650
    }
    $apk = "$work\runner.apk"
    & "$buildTools\apksigner.bat" sign --ks $ks --ks-pass pass:android --out $apk "$work\aligned.apk"
    & "$buildTools\apksigner.bat" verify --verbose $apk
    & "$buildTools\zipalign.exe" -c -P 16 4 $apk
    Assert-Mc2Manifest $apk
    $zip = [IO.Compression.ZipFile]::OpenRead($apk)
    try {
        $files = $zip.Entries.FullName
        foreach ($name in ($scripts + @('index.html','room.js','bot.js','pilot.js','session.js','diagnostics.js','preload.js','frames.js','hot.js','mc2hot.wasm','touch-layout.js'))) { if ("assets/$name" -notin $files) {throw "missing $name"} }
        if ($files -match '\.(apk|zip|so|pak|obb|mp4|ogg)$' -or 'classes.dex' -notin $files) { throw 'Unexpected APK contents' }
    } finally { $zip.Dispose() }
    Copy-Item $apk out\MC2-Runner-debug.apk -Force
    Get-FileHash out\MC2-Runner-debug.apk | Format-List Path,Hash
} finally { Pop-Location }
