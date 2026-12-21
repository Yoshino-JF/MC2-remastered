// All geometry uses the game's 800 by 480 coordinate space. The overlay
// never creates an extra Android pointer or steals the camera's second finger.
export const keys=['move','fire','aim','crouch'];
const defaults={
  move:[138,357,152],fire:[685,354,96],aim:[753,432,64],crouch:[268,423,68]
};
const controls={
  move:['move_dead_zone','Thumbstick_move','MoveThumbstickContainer'],
  fire:['Fire'],aim:['iron_sight'],crouch:['crouch']
};
const labels={move:'移动',fire:'开火',aim:'瞄准',crouch:'蹲伏'};
const clip=(n,lo,hi)=>Math.min(hi,Math.max(lo,n));
const finite=(n,fallback)=>Number.isFinite(n)?n:fallback;
const STORE='runner.touch-layout.v1';

export function normalize(value={}) {
  const out={enabled:value?.enabled===true,opacity:clip(finite(value?.opacity,75),30,100)};
  for(const key of keys){
    const item=value?.[key], [x,y,d]=defaults[key];
    const size=clip(finite(item?.size,100),70,150);
    const edge=d*size/200+5;
    out[key]={size,x:clip(finite(item?.x,x),edge,800-edge),y:clip(finite(item?.y,y),119+edge,480-edge)};
  }
  return out;
}
export function diameter(key,item){return defaults[key][2]*item.size/100;}
export function targets(rects,state={}){
  const map=new Map(rects.filter(r=>r.alpha>8 && r.cx>=0 && r.cx<800 && r.cy>=0 && r.cy<480).map(r=>[r.name,r]));
  if(state.paused||state.cutscene||state.loadout||state.qte||!map.has('Thumbstick_camera'))return {};
  const active={};
  for(const k of keys){
    const rect=controls[k].map(n=>map.get(n)).find(Boolean);
    if(rect)active[k]=rect;
  }
  return active;
}
export function hit(layout,active,x,y){
  let best=null,dist=1;
  for(const k of keys){
    if(!active[k])continue;
    const item=layout[k],d=Math.hypot(x-item.x,y-item.y)/(diameter(k,item)*0.5);
    if(d<=dist){best=k;dist=d;}
  }
  return best;
}
export function overlaps(layout){
  return keys.some((a,i)=>keys.slice(i+1).some(b=>{
    const A=layout[a],B=layout[b];
    return Math.hypot(A.x-B.x,A.y-B.y)<(diameter(a,A)+diameter(b,B))/2+3;
  }));
}

export class TouchRouter {
  constructor(paint){this.paint=paint;this.down=new Map();}
  reset(){
    for(const p of this.down.values())if(p.key)this.paint(p.key,false,0,0);
    this.down.clear();
  }
  route(layout,active,camera,action,x,y,id){
    if(action===1){
      const k=hit(layout,active,x,y);
      let dest=active[k];
      // Hidden native buttons are still touchable. Relocate those gestures
      // to the game's own verified camera point once their button has moved.
      if(!dest && camera && Object.values(active).some(r=>
        x>=r.x0-20&&x<=r.x1+20&&y>=r.y0-20&&y<=r.y1+20))dest=camera;
      if(dest)this.down.set(id,{key:k,x,y,ax:dest.cx,ay:dest.cy});
    }
    const p=this.down.get(id);
    if(!p)return [x,y];
    if(action===0){this.down.delete(id);if(p.key)this.paint(p.key,false,0,0);}
    if(x<0 || y<0)return [x,y];
    let dx=x-p.x,dy=y-p.y;
    if(p.key==='move'){
      const range=diameter('move',layout.move)*0.32;
      const scale=1/Math.max(range,Math.hypot(dx,dy));
      dx*=scale;dy*=scale;
      if(action!==0)this.paint('move',true,dx,dy);
      dx*=62;dy*=62;
    }else if(p.key){
      if(action!==0)this.paint(p.key,true,0,0);
      if(p.key!=='fire')dx=dy=0;
    }
    return [clip(Math.round(p.ax+dx),0,799),clip(Math.round(p.ay+dy),0,479)];
  }
}

const paths={
  move:'<circle cx="50" cy="50" r="34" stroke-dasharray="2 4"/><path d="M44 15l6-6 6 6M85 44l6 6-6 6M44 85l6 6 6-6M15 44l-6 6 6 6"/><g class="stick"><circle cx="50" cy="50" r="18" fill="currentColor" fill-opacity=".3"/><circle cx="50" cy="50" r="13" stroke-width="1"/></g>',
  fire:'<g transform="rotate(35 50 50)" stroke-width="3.8"><path d="M43 58V34l7-12 7 12v24ZM42 65h16M46 72h8"/><path d="M33 40v15M67 40v15" opacity=".65"/></g>',
  aim:'<circle cx="50" cy="50" r="21" stroke-width="4"/><path d="M50 19v18m0 26v18M19 50h18m26 0h18" stroke-width="4"/><circle cx="50" cy="50" r="3" fill="currentColor"/>',
  crouch:'<circle cx="56" cy="29" r="6" fill="currentColor"/><path d="M48 40 35 56l18 5-10 14m-8-19 4 13-15 2m22-29 10 8 14-3m-15-4 17-2" stroke-width="6"/>'
};
function makePad(k){
  const button=document.createElement('button');
  button.type='button';button.className='pad-key';button.dataset.key=k;
  button.setAttribute('aria-label',labels[k]);
  button.innerHTML='<svg viewBox="0 0 100 100" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="50" cy="50" r="47" class="rim"/>'+paths[k]+'</svg>';
  return button;
}
function place(btn,k,layout){
  const p=layout[k];
  Object.assign(btn.style,{left:p.x/8+'%',top:p.y/4.8+'%',width:diameter(k,p)/8+'%',opacity:layout.opacity/100});
}
function read(){
  try{return normalize(JSON.parse(localStorage.getItem(STORE)));}catch{return normalize();}
}

export function setupTouchLayout(canvas,worker){
  const el=id=>document.getElementById(id);
  const panel=el('pad-editor'),board=el('pad-board'),enable=el('pad-enable');
  const size=el('pad-size'),opacity=el('pad-opacity'),save=el('pad-save');
  let config=read(),draft,selected='move',drag=null,solo=false,state={},active={},camera,hidden='';
  const layer=document.createElement('div');
  layer.id='pad-live';layer.hidden=true;layer.setAttribute('aria-hidden','true');
  document.body.append(layer);
  const live={},edit={};
  for(const k of keys){
    const b=live[k]=makePad(k);b.tabIndex=-1;layer.append(b);
    const e=edit[k]=makePad(k);board.append(e);
    e.addEventListener('click',()=>{selected=k;draw();});
    e.addEventListener('pointerdown',ev=>{
      if(drag)return;
      const box=board.getBoundingClientRect();
      selected=k;drag={id:ev.pointerId,x:ev.clientX,y:ev.clientY,px:draft[k].x,py:draft[k].y,box};
      e.setPointerCapture(ev.pointerId);draw();
    });
    e.addEventListener('pointermove',ev=>{
      if(!drag||drag.id!==ev.pointerId)return;
      draft[k].x=drag.px+(ev.clientX-drag.x)*800/drag.box.width;
      draft[k].y=drag.py+(ev.clientY-drag.y)*480/drag.box.height;
      draft=normalize(draft);draw();
    });
    e.addEventListener('lostpointercapture',ev=>{if(drag?.id===ev.pointerId)drag=null;});
  }
  const router=new TouchRouter((key,on,x,y)=>{
    live[key].classList.toggle('pressed',on);
    if(key==='move')live[key].querySelector('.stick').setAttribute('transform','translate('+x*26+' '+y*26+')');
  });
  function persist(){
    enable.checked=config.enabled;
    el('pad-summary').textContent=config.enabled?'自定义按键':'原版按键';
    try{localStorage.setItem(STORE,JSON.stringify(config));}catch{el('pad-summary').textContent+=' · 仅本次';}
  }
  function draw(){
    for(const k of keys){
      place(edit[k],k,draft);
      edit[k].classList.toggle('selected',selected===k);
      edit[k].setAttribute('aria-pressed',String(selected===k));
    }
    size.value=draft[selected].size;opacity.value=draft.opacity;
    el('pad-name').textContent=labels[selected];
    el('pad-scale').textContent=size.value+'%';el('pad-alpha').textContent=opacity.value+'%';
    save.disabled=overlaps(draft);
    el('pad-tip').textContent=save.disabled?'按键重叠，请拖开后保存':'拖动按键调整位置，点选后调整大小';
    panel.classList.toggle('conflict',save.disabled);
  }
  function close(){drag=null;panel.hidden=true;el('pad-edit').focus();}
  enable.checked=config.enabled;
  el('pad-summary').textContent=config.enabled?'自定义按键':'原版按键';
  enable.onchange=()=>{config.enabled=enable.checked;persist();};
  el('pad-edit').onclick=()=>{draft=normalize(config);panel.hidden=false;draw();el('pad-close').focus();};
  size.oninput=()=>{draft[selected].size=+size.value;draft=normalize(draft);draw();};
  opacity.oninput=()=>{draft.opacity=+opacity.value;draw();};
  el('pad-reset').onclick=()=>{draft=normalize();draw();};
  el('pad-close').onclick=close;
  save.onclick=()=>{if(!overlaps(draft)){config=normalize({...draft,enabled:true});persist();close();}};
  panel.addEventListener('keydown',e=>{if(e.key==='Escape')close();});
  function fit(){
    const r=canvas.getBoundingClientRect();
    Object.assign(layer.style,{left:r.left+'px',top:r.top+'px',width:r.width+'px',height:r.height+'px'});
  }
  window.addEventListener('resize',fit);
  function sync(rects=[]){
    active=solo&&config.enabled?targets(rects,state):{};
    camera=rects.find(r=>r.name==='Thumbstick_camera'&&r.alpha>8);
    const names=[];
    for(const k of keys){
      live[k].hidden=!active[k];
      if(active[k]){place(live[k],k,config);names.push(...controls[k]);}
    }
    layer.hidden=!names.length;
    if(!layer.hidden)fit();
    if(hidden!==names.join()){
      hidden=names.join();
      worker.postMessage({type:'hidehud',names});
    }
  }
  function release(){router.reset();}
  window.addEventListener('blur',release);
  document.addEventListener('visibilitychange',()=>{if(document.hidden)release();});
  return {
    start(enabled){solo=enabled;sync();},
    state(m){
      const wasBlocked=state.cutscene||state.paused||state.qte||state.loadout;
      state=m;
      if(wasBlocked||m.cutscene||m.paused||m.qte||m.loadout){release();sync();}
    },
    layout:sync,
    touch(action,x,y,id){return router.route(config,active,camera,action,x,y,id);}
  };
}
