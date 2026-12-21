#requires -Version 7.0
param([Parameter(Mandatory)][string]$Folder)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$d=(Resolve-Path -LiteralPath $Folder).Path
javac -encoding UTF-8 -d $d "$PSScriptRoot/SequenceReport.java" "$PSScriptRoot/EffectsReport.java"
java '-Djava.awt.headless=true' -cp $d EffectsReport $d
Copy-Item -LiteralPath "$PSScriptRoot/effects.html" -Destination "$d/index.html"
