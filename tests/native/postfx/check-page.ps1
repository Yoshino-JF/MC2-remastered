#requires -Version 7.0
param([Parameter(Mandatory)][string]$Folder,[string]$Browser="C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe")
$ErrorActionPreference='Stop'
$d=(Resolve-Path -LiteralPath $Folder).Path
$probe=@'
<script>
(async()=>{
 const verify=(v,label)=>{if(!v)throw new Error(label)};
 for(const s of ['oil','prison','burst','menu']){
   $(s).click();
   const fallback=['burst','menu'].includes(s);
   for(const m of fallback?['original']:['enhanced','layers','protected','cavity','tone']){
     if(!fallback)$(m).click();
     const split=!fallback&&['enhanced','tone'].includes(m);
     verify(slider.hidden===!split&&$('left').hidden===!split,'layout');
     verify($('layers').disabled===fallback,'bypass');
     verify($('legend').textContent.length>8,'legend');
     for(const id of split?['right','left']:['right']){
       const im=$(id);
       if(!im.complete)await new Promise((ok,bad)=>{im.onload=ok;im.onerror=()=>bad(Error(im.src))});
       const name=id==='right'?(split?'enhanced':m):m==='tone'?'tone':'original';
       verify(im.naturalWidth>0&&im.src.endsWith(s+'-'+name+'.png'),im.src);
     }
     verify($('large').href===$('right').src,'link');
   }
 }
 $('oil').click();$('enhanced').click();slider.value=173;slider.oninput();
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
    Write-Output 'PASS two active scenes, five modes, two fallbacks, links and slider'
}finally{Remove-Item -LiteralPath $test}
