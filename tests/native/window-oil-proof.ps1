#requires -Version 7.0
# Inspect only the local oil-rig trial captures. Never persist UI pixels or assets.
param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$shots=@{}
try {
    foreach($name in 'burst','scope','normal','weapon','look'){
        $file=(Resolve-Path -LiteralPath (Join-Path $Directory "$name.png")).Path
        $image=$shots[$name]=[System.Drawing.Bitmap]::FromFile($file)
        if($image.Width -ne 2436 -or $image.Height -ne 1120){throw "Unexpected dimensions of $name"}
        $red=0
        foreach($x in 1160..1280){foreach($y in 514..625){
            $c=$image.GetPixel($x,$y)
            if($c.R -gt 200 -and $c.G -lt 60 -and $c.B -lt 60){$red++}
        }}
        Write-Host "$name reticleRed=$red"
        if(($name -eq 'scope' -and $red -lt 350) -or ($name -ne 'scope' -and $red -gt 120)){
            throw "Inspect reticle on $name"
        }
    }
    # Thresholded white digits, not the translucent panel or animated model.
    foreach($name in 'burst','normal','weapon','look'){
        $ref=if($name -eq 'look'){'weapon'}else{'scope'}
        $different=0
        foreach($x in 1964..2135){foreach($y in 61..88){
            if(($shots[$ref].GetPixel($x,$y).GetBrightness() -gt .74) -xor
               ($shots[$name].GetPixel($x,$y).GetBrightness() -gt .74)){$different++}
        }}
        Write-Host "$name vs $ref ammoMaskDelta=$different"
        if(($name -eq 'weapon' -and $different -lt 180) -or ($name -ne 'weapon' -and $different -gt 105)){
            throw "Inspect ammo digits on $name"
        }
    }
    $changed=$samples=0
    for($x=400;$x -lt 1800;$x+=8){for($y=315;$y -lt 610;$y+=8){
        $samples++
        $delta=$shots.look.GetPixel($x,$y).GetBrightness()-$shots.weapon.GetPixel($x,$y).GetBrightness()
        if([Math]::Abs($delta) -gt .12){$changed++}
    }}
    Write-Host "Scene delta after drag $changed/$samples"
    if($changed -lt .15*$samples){throw 'No clear scene change after edge drag'}
    Write-Host 'PASS reticle toggled, ammo display changed only on switch, scene changed on drag'
} finally {
    foreach($shot in $shots.Values){$shot.Dispose()}
}
