#requires -Version 7.0
param([Parameter(Mandatory)][string]$Folder,[string]$Browser="C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe")
$ErrorActionPreference='Stop'
$d=(Resolve-Path -LiteralPath $Folder).Path
$probe=@'
<script>
(async()=>{
 const verify=(v,label)=>{if(!v)throw new Error(label)};
 for(const s of ['3900','4020','4210','4260','4309','4359','4400']){
   $(s).click();
   for(const m of document.querySelectorAll('#modes button')){
     m.click();
     if($('af2')){
       verify(document.querySelectorAll('tr[data-mode]').length===6,'mode data');
       verify(document.querySelector('tr.chosen')?.dataset.mode===m.id,'selected data');
     }
     verify($('legend').textContent.length>8,'legend');
     verify($('label').textContent.includes(s),'label');
     for(const id of ['right','left']){
       const im=$(id);
       if(!im.complete)await new Promise((ok,bad)=>{im.onload=ok;im.onerror=()=>bad(Error(im.src))});
       const name=id==='right'?m.id:'base';
       verify(im.naturalWidth===1280&&im.naturalHeight===720&&im.src.endsWith(name+'-'+s+'.png'),im.src);
     }
     verify($('large').href===$('right').src,'link');
   }
 }
 slider.value=173;slider.oninput();
 verify(view.style.getPropertyValue('--pct')==='17.3%','divider');
 document.body.textContent='VIEW_PASS'
})().catch(e=>document.body.textContent='VIEW_FAIL '+e.message)
</script>
'@
$test=Join-Path $d ('check-'+[guid]::NewGuid().ToString('N')+'.html')
$profile=Join-Path $d ('browser-'+[guid]::NewGuid().ToString('N'))
(Get-Content -LiteralPath "$d/index.html" -Raw).Replace('</html>',$probe+'</html>')|Set-Content -LiteralPath $test -Encoding utf8
try{
    $dom=& $Browser --headless --disable-gpu --disable-background-networking --no-first-run --disable-extensions --no-default-browser-check "--user-data-dir=$profile" --virtual-time-budget=10000 --dump-dom ([uri]$test).AbsoluteUri 2> "$d/browser.log" | Out-String
    if($LASTEXITCODE -or $dom -notmatch '<body>VIEW_PASS</body>'){throw $dom.Substring([math]::Max(0,$dom.Length-300))}
    Write-Output 'PASS 7 frames, all available comparisons, links and slider'
}finally{Remove-Item -LiteralPath $test}
