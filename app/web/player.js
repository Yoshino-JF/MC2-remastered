import {importGame} from './local-game.js';
import {transferPreview} from './native-frame.js';

const el=id=>document.getElementById(id);
const base=new URL('game/',location.href),bridge=window.RetroPreview;
const wait=el('wait'),panel=el('panel'),files=el('files'),load=el('load'),choose=el('choose');
let busy=false,attempt=0;
function show(importing,message){
  wait.hidden=true;
  panel.hidden=false;
  files.hidden=!importing;
  choose.hidden=importing;
  el('heading').textContent=importing?'导入游戏资源':'黑色飞马';
  el('note').textContent=message;
  load.textContent=importing?'导入并开始':'继续游戏';
  busy=false;
}
function selectFiles(){
  show(true,'选择配套的 1.0.5 版 APK 和数据包。只需导入一次。');
}
async function visible(){
  if(!document.hidden)return;
  await new Promise(resolve=>{
    function wake(){if(!document.hidden){document.removeEventListener('visibilitychange',wake);resolve();}}
    document.addEventListener('visibilitychange',wake);wake();
  });
}
async function launch(importing){
  if(busy)return;
  const apk=el('apk').files[0],zip=el('data-zip').files[0];
  if(importing && (!apk || !zip)){show(true,'请选择游戏 APK 和数据包 ZIP。');return;}
  busy=true;
  const id=++attempt;
  panel.hidden=true;
  wait.hidden=false;
  try{
    if(importing){
      wait.textContent='正在检查资源…';
      await importGame(apk,zip,base,p=>{
        if(p.active && p.total)wait.textContent='正在导入 '+Math.floor(100*p.loaded/p.total)+'%';
      },visible);
      importing=false;
    }
    if(document.hidden){show(false,'游戏已就绪。');return;}
    wait.textContent='正在读取游戏…';
    await transferPreview(bridge,caches,base,p=>{wait.textContent='正在读取 '+p+'%';});
    // LiveMenu finishes its caller on a successful handoff. If Android denies
    // the transition, offer a manual retry instead of looping on focus.
    setTimeout(()=>{if(attempt===id && busy)show(false,'点击继续游戏，或重新选择资源。');},2500);
  }catch(e){show(importing,e.message || '读取失败，请重试。');}
}
load.onclick=()=>launch(!files.hidden);
choose.onclick=selectFiles;
async function init(){
  const lib=await caches.match(new URL('libsandstorm2.so',base).href,{cacheName:'mc2-local-game-v1'});
  if(!lib?.ok){selectFiles();return;}
  if(new URL(location.href).searchParams.has('restore')){show(false,'游戏已就绪。');return;}
  await launch(false);
}
init().catch(()=>show(true,'无法读取本机缓存，请检查存储空间后重试。'));
