#requires -Version 7.0
param([Parameter(Mandatory)][string]$Folder,[string]$Browser="C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe",[switch]$TextureCache,[switch]$Effects)
$ErrorActionPreference='Stop'
$d=(Resolve-Path -LiteralPath $Folder).Path
$probe=@'
<script>
(async()=>{
 const verify=(v,label)=>{if(!v)throw new Error(label)};
 for(const s of ['oil','prison','burst','menu']){
   $(s).click();
   const fallback=['burst','menu'].includes(s);
   const modes=['combined','af','aa','map','pair'];
   if(!$('mobile').hidden)modes.push('mobile');
   for(const m of fallback?['original']:modes){
     if(!fallback)$(m).click();
     const split=!fallback&&['combined','af','aa','mobile'].includes(m);
     verify(slider.hidden===!split&&$('left').hidden===!split,'layout');
     verify($('af').disabled===fallback,'bypass');
     verify($('legend').textContent.length>8,'legend');
     for(const id of split?['right','left']:['right']){
       const im=$(id);
       if(!im.complete)await new Promise((ok,bad)=>{im.onload=ok;im.onerror=()=>bad(Error(im.src))});
       const name=id==='right'?m:'original';
       verify(im.naturalWidth>0&&im.src.endsWith(s+'-'+name+'.png'),im.src);
     }
     verify($('large').href===$('right').src,'link');
   }
 }
 $('oil').click();$('combined').click();slider.value=173;slider.oninput();
 verify(view.style.getPropertyValue('--pct')==='17.3%','divider');
 document.body.textContent='VIEW_PASS'
})().catch(e=>document.body.textContent='VIEW_FAIL '+e.message)
</script>
'@
if($TextureCache){
    $probe=@'
<script>
(async()=>{
  if(!scenes.length)throw Error('missing scenes');
  for(const [i,s] of scenes.entries()){
    $('#scenes').children[i].click();
    if(!$('#stats').textContent.includes(s+' RGB_changed='))throw Error('no stats '+s);
    for(const [id,name] of [['#left','original'],['#right','enhanced']]){
      const im=$(id);
      if(!im.complete)await new Promise((ok,bad)=>{im.onload=ok;im.onerror=()=>bad(Error(im.src))});
      if(im.naturalWidth!==1280||im.naturalHeight!==720||!im.src.endsWith(s+'-'+name+'.png'))throw Error(im.src);
    }
    for(const b of document.querySelectorAll('[data-x]')){
      b.click();
      if(view.style.getPropertyValue('--pos')!==b.dataset.x+'%')throw Error('button');
    }
    bar.value=23;bar.oninput();
    if(view.style.getPropertyValue('--pos')!=='23%')throw Error('slider');
  }
  document.body.style.background='#12c891';
  document.body.textContent='VIEW_PASS'
})().catch(e=>document.body.textContent='VIEW_FAIL '+e.message)
</script>
'@
}
if($Effects){
    $probe=@'
<script>
(async()=>{
  if(scenes.length!==3||choices.length!==6)throw Error('missing views');
  for(const [i,s] of scenes.entries()){
    $('#shots').children[i].click();
    for(const [j,[key,label]] of choices.entries()){
      $('#filters').children[j].click();
      for(const [id,name] of [['#left','base'],['#right',key]]){
        const im=$(id);
        if(!im.complete)await new Promise((ok,bad)=>{im.onload=ok;im.onerror=()=>bad(Error(im.src))});
        if(im.naturalWidth!==1280||im.naturalHeight!==720||!im.src.endsWith(name+'-'+s+'.png'))throw Error(im.src);
      }
      if($('#full').href!==$('#right').src||!$('#name').textContent.includes(label))throw Error('link or name');
    }
  }
  for(const b of document.querySelectorAll('[data-x]')){
    b.click();if(view.style.getPropertyValue('--pos')!==b.dataset.x+'%')throw Error('button');
  }
  bar.value=23;bar.oninput();
  if(view.style.getPropertyValue('--pos')!=='23%')throw Error('slider');
  document.body.style.background='#12c891';
  document.body.textContent='VIEW_PASS'
})().catch(e=>document.body.textContent='VIEW_FAIL '+e.message)
</script>
'@
}
$test=Join-Path $d ('check-'+[guid]::NewGuid().ToString('N')+'.html')
$profile=Join-Path $d ('browser-'+[guid]::NewGuid().ToString('N'))
(Get-Content -LiteralPath "$d/index.html" -Raw).Replace('</html>',$probe+'</html>')|Set-Content -LiteralPath $test -Encoding utf8
try{
    if($TextureCache -or $Effects){
        # Edge can relaunch without inheriting the stdout pipe. Check a fresh
        # screenshot for the success color set only after all DOM assertions.
        $shot="$profile.png"
        & $Browser --headless --disable-gpu --disable-background-networking --no-first-run --disable-extensions --no-default-browser-check "--user-data-dir=$profile" --virtual-time-budget=10000 "--screenshot=$shot" ([uri]$test).AbsoluteUri 2> "$d/browser.log" | Out-Null
        $timer=[Diagnostics.Stopwatch]::StartNew()
        while($timer.Elapsed.TotalSeconds -lt 20){
            if(Test-Path -LiteralPath $shot){
                try{$image=[System.Drawing.Bitmap]::new($shot)}catch{Start-Sleep -Milliseconds 100;continue}
                try{
                    if($image.GetPixel(50,50).Name -ne 'ff12c891'){throw "Browser assertion failed. See $shot"}
                }finally{$image.Dispose()}
                if($Effects){Write-Output 'PASS 18 views, links, images, labels, slider and split controls'}
                else{Write-Output 'PASS texture cache images, metrics, controls and slider'}
                return
            }
            Start-Sleep -Milliseconds 100
        }
        throw "No browser screenshot $shot"
    }
    $dom=& $Browser --headless --disable-gpu --disable-background-networking --no-first-run --disable-extensions --no-default-browser-check "--user-data-dir=$profile" --virtual-time-budget=10000 --dump-dom ([uri]$test).AbsoluteUri 2> "$d/browser.log" | Out-String
    if($LASTEXITCODE -or $dom -notmatch '<body>VIEW_PASS</body>'){throw $dom.Substring([math]::Max(0,$dom.Length-300))}
    Write-Output 'PASS two active scenes, all enabled modes, two fallbacks, links and slider'
}finally{Remove-Item -LiteralPath $test}
