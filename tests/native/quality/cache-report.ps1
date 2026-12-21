#requires -Version 7.0
param([Parameter(Mandatory)][string]$Folder,[Parameter(Mandatory)][ValidateSet('oil','menu','prison','burst')][string[]]$Scenes)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$folder=(Resolve-Path -LiteralPath $Folder).Path
$metrics=java '-Djava.awt.headless=true' "$PSScriptRoot/Report.java" $folder 1280 720 --cache @Scenes
$metrics | Set-Content "$folder/pixels.txt"
$lines=@(Get-Content "$folder/cache.txt") + @($metrics)
$page=Get-Content -Raw "$PSScriptRoot/cache.html"
$page.Replace('SCENE_JSON',(ConvertTo-Json -InputObject @($Scenes) -Compress)).Replace('RESULT_JSON',(ConvertTo-Json -InputObject $lines -Compress)) |
    Set-Content "$folder/index.html" -Encoding utf8
$metrics
