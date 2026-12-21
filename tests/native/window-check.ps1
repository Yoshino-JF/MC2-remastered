# Sourced in a brand-new cache-lab directory by build-cache-lab.ps1.
# Do not run the normal importer, texture UI or profile manager in this package.
$tag='rd-window-'+(Split-Path $work -Leaf).Substring(10)
if($tag -cnotmatch '^rd-window-[a-f0-9]{32}$'){throw 'Expected private window test workspace'}
$activity=$activity.Replace('.lab.Lab"','.lab.LiveMenu"')
$sources=@($sources | Where-Object {$_ -notmatch '/(TexturePack|TextureMenu|Preview|PreviewBridge)\.java$'})
$profile=Get-Content native/preview/Preview.java -Raw
$profile=$profile.Replace('context.getFilesDir(),"profiles/mc2-105"','context.getCacheDir(),"'+$tag+'"')
if(!$profile.Contains($tag) -or $profile.Contains('profiles/mc2-105')){throw 'Check profile isolation'}
[IO.File]::WriteAllText("$work/Preview.java",$profile)
$sources+="$work/Preview.java"
$bridge=Get-Content native/preview/PreviewBridge.java -Raw
$first=$bridge.IndexOf('    @JavascriptInterface public String textureStatus()')
$last=$bridge.IndexOf('    @JavascriptInterface public void copyLast()')
if($first -lt 0 -or $last -le $first){throw 'Check diagnostics bridge'}
$bridge=$bridge.Remove($first,$last-$first).Replace('input.start()','input.start(true)').Replace('"rd-live"','"'+$tag+'"')
if(!$bridge.Contains('input.start(true)') -or !$bridge.Contains($tag)){throw 'Cache-only mode not installed'}
[IO.File]::WriteAllText("$work/PreviewBridge.java",$bridge)
$sources+="$work/PreviewBridge.java"
$live=Get-Content "$work/LiveMenu.java" -Raw
$live=$live.Replace('"rd-live"','"'+$tag+'"').Replace('TextureMenu.path(this)','""')
if(!$live.Contains($tag) -or $live.Contains('TextureMenu')){throw 'Check live settings isolation'}
[IO.File]::WriteAllText("$work/LiveMenu.java",$live)
Write-Host "PASS private profile and settings $tag"

