import {importGame} from './local-game.js';
import {setupPreview,transferPreview} from './native-frame.js';

const get=id=>document.getElementById(id);
const base=new URL('game/',location.href);
const bridge=window.RetroPreview;
const message=get('rd-message'),start=get('rd-menu'),files=get('files'),note=get('import-note');
const mainControls=[...document.querySelectorAll('main button,main input,main select')];
let ready=false,busy=false;
function showReady(value){
  ready=value;
  message.textContent=ready?'本地资源已就绪':'首次运行需要导入游戏资源';
  start.textContent=ready?'启动游戏':'选择游戏文件';
  start.disabled=false;
}
function lock(){
  busy=true;
  const disabled=mainControls.map(el=>el.disabled);
  mainControls.forEach(el=>el.disabled=true);
  return ()=>{mainControls.forEach((el,i)=>el.disabled=disabled[i]);busy=false;};
}
async function boot(){
  if(busy)return;
  if(!ready){files.showModal();return;}
  const release=lock();
  message.textContent='正在校验本地资源…';
  start.textContent='准备中…';
  try{
    await transferPreview(bridge,caches,base,p=>{start.textContent='读取资源 '+p+'%';});
    message.textContent='本地资源已就绪';
  }catch(e){message.textContent='启动失败 · '+e.message;}
  finally{start.textContent='启动游戏';release();}
}
async function importFiles(){
  if(busy)return;
  const apk=get('apk').files[0],zip=get('data-zip').files[0];
  if(!apk || !zip){note.textContent='请同时选择 APK 和数据包 ZIP。';return;}
  const release=lock();
  const inputs=[...files.querySelectorAll('input,button')];
  inputs.forEach(el=>el.disabled=true);
  note.textContent='正在检查资源…';
  try{
    await importGame(apk,zip,base,p=>{
      if(p.active && p.total)note.textContent='正在导入 '+Math.floor(100*p.loaded/p.total)+'%';
    },async()=>{
      if(document.hidden)await new Promise(resolve=>{
        const wake=()=>{if(!document.hidden){document.removeEventListener('visibilitychange',wake);resolve();}};
        document.addEventListener('visibilitychange',wake);wake();
      });
    });
    files.close();
    get('apk').value=get('data-zip').value='';
    note.textContent='已导入的设备无需重复操作。';
    showReady(true);
  }catch(e){note.textContent=e.message;}
  finally{inputs.forEach(el=>el.disabled=false);release();}
}
async function init(){
  setupPreview();
  if(!bridge){message.textContent='请从 Android 启动器打开';return;}
  start.onclick=boot;
  get('resources').onclick=()=>files.showModal();
  files.oncancel=e=>{if(busy)e.preventDefault();};
  get('cancel').onclick=()=>files.close();
  get('load').onclick=importFiles;
  try{
    const library=await caches.match(new URL('libsandstorm2.so',base).href,{cacheName:'mc2-local-game-v1'});
    showReady(!!library?.ok);
  }catch{showReady(false);message.textContent='无法访问本地缓存，请检查可用空间。';}
}
const terrain=get('terrain');
for(let i=0;i<28;i++){
  const line=document.createElementNS('http://www.w3.org/2000/svg','path');
  line.setAttribute('d','M '+(-220+i*17)+' 530 C '+(130+i*17)+' 320 '+(-160+i*13)+' 220 '+(155+i*15)+' 130 S '+(335+i*18)+' 0 '+(510+i*17)+' -60');
  terrain.append(line);
}
init().catch(e=>{message.textContent='初始化失败 · '+e.message;});
