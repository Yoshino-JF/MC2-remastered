import {checkCachedLibrary} from './cache-lab.js';
import {ranges} from './ranges.js';
function encode(b){
  if(b.toBase64)return b.toBase64();
  let text='';
  for(let p=0;p<b.length;p+=8192)text+=String.fromCharCode(...b.subarray(p,p+8192));
  return btoa(text);
}
// The original logo and cinematic are one local movie, outside the guest pack.
// A missing or incompatible optional video must not block the campaign.
async function prepareMovie(bridge,storage,base){
  if(!bridge.needsMovie || !bridge.needsMovie())return;
  const url=new URL('GloftBPHP/data/intro/logo.mp4',base).href;
  const response=await storage.match(url,{cacheName:'mc2-local-game-v1'});
  if(!response?.ok)return;
  const blob=await response.blob();
  if(blob.size!==26960292)return;
  for(let p=0;p<blob.size;p+=98304){
    const block=new Uint8Array(await blob.slice(p,p+98304).arrayBuffer());
    if(!bridge.moviePart(p,encode(block)))return;
  }
}
// The Android activity owns the sole preset. Legacy preferences remain untouched.
export async function transferPreview(bridge,storage,base,progress){
  const launch=async()=>{
    try{await prepareMovie(bridge,storage,base);}catch{ /* optional cached movie */ }
    return bridge.showMenu();
  };
  let ready=false,done=false;
  try{
    await checkCachedLibrary({part:(p,b)=>bridge.part(p,b),open:ok=>{ready=ok;}},storage,base);
    if(!ready)throw Error('未找到匹配的游戏库');
    if(!bridge.begin())throw Error('无法准备原生缓存，请检查可用空间');
    if(bridge.cached()){
      if(!await launch())throw Error('渲染器仍在退出');
      done=true;
      progress(100);
      return;
    }
    const total=ranges.reduce((sum,r)=>sum+r[3],0);
    let sent=0;
    let previous,blob;
    for(const [name,size,first,count,offset] of ranges){
      if(offset!==sent||first+count>size)throw Error('读取范围不匹配');
      if(previous!==name){
        const response=await storage.match(new URL(name,base).href,{cacheName:'mc2-local-game-v1'});
        if(!response?.ok)throw Error('缺少 '+name.split('/').at(-1));
        blob=await response.blob();
        previous=name;
      }
      if(blob.size!==size)throw Error('资源版本不匹配');
      for(let p=0;p<count;p+=98304){
        const block=blob.slice(first+p,first+Math.min(p+98304,count));
        const data=new Uint8Array(await block.arrayBuffer());
        if(!bridge.append(sent,encode(data)))throw Error('资源传输失败，请预留 340 MiB 空间');
        sent+=data.length;
        progress(Math.floor(100*sent/total));
      }
    }
    if(sent!==total||!await launch())throw Error('缓存校验失败或渲染器仍在退出');
    done=true;
  }finally{if(!done)bridge.cancel();}
}
export function setupPreview(){
  const get=id=>document.getElementById(id);
  const hud=get('rd-hud'),bridge=window.RetroPreview;
  if(!bridge || !hud)return;
  const refresh=()=>{
    hud.checked=bridge.hud();
    get('rd-textures').textContent='材质包 · '+bridge.textureStatus();
  };
  hud.onchange=()=>bridge.setHud(hud.checked);
  get('rd-textures').onclick=()=>bridge.textureMenu();
  get('rd-saves').onclick=()=>bridge.saves();
  get('copy').onclick=()=>bridge.copyLast();
  window.addEventListener('focus',refresh);
  document.addEventListener('visibilitychange',()=>{if(!document.hidden)refresh();});
  refresh();
}
