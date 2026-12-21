import {Room} from './room.js';
import {automate,reader} from './lobby.js';
const el=id=>document.getElementById(id);
export function setupSession(player) {
  const mode=el('mode'), join=el('join'), info=el('mode-info');
  const messages={
    solo:'离线战役 · 默认简体中文。旧档如显示英文，请在 Options → Language 选择中国国旗。',
    practice:'进入多人 → 本地 Wi-Fi → 创建比赛。陪练会尝试自动入房，必要时可切换席位手动加入。',
    host:'同一 Wi-Fi 下开房。把屏幕上的地址和房间码告诉朋友，再进游戏的本地 Wi-Fi 创建比赛。',
    join:'填入朋友屏幕上的地址和房间码，再从游戏的本地 Wi-Fi 列表加入。'
  };
  mode.onchange=()=>{
    join.hidden=mode.value!=='join';
    el('preload-row').hidden=mode.value!=='solo';
    info.textContent=messages[mode.value];
  };
  mode.onchange();
  const panel=el('session'), label=el('session-info'), swap=el('swap'), difficulty=el('difficulty');
  const status=text=>{label.textContent=text;};
  const board=new Room();
  let active='solo', guest, guestCanvas, driving=false, guestReady=false, addr, title='';
  function attach(worker,id) {
    let ip;
    board.join(id,m=>{
      if(m.op==='hello') ip=m.ip;
      else worker.postMessage({type:'packet',packet:m});
    });
    worker.addEventListener('message',({data:m})=>{if(m.type==='wire') board.route(id,m.packet);});
    return ip;
  }
  function connectNative(isHost) {
    return new Promise((resolve,reject)=>{
      const api=window.LocalRoom;
      if(!api){reject(Error('请使用支持局域网的安卓启动器。'));return;}
      let ready=false;
      window.mc2Lan=(event,id,text)=>{
        const fail=reason=>{
          if(ready){status(reason);player.postMessage({type:'lost'});}
          else {api.close();reject(Error(reason));}
        };
        if(event==='error') {fail(text);return;}
        if(event==='host') {ready=true;title=text;status(title);resolve(addr);return;}
        if(event==='leave') {
          if(isHost){board.leave(id);status(title+' · '+board.peers.size+' 人');}
          else fail('房主已离开，请重新进入');
          return;
        }
        if(event==='peer' && isHost) {
          board.join(id,packet=>api.send(id,JSON.stringify(packet)));
          status(title+' · '+board.peers.size+' 人');return;
        }
        if(event!=='packet')return;
        let packet;
        try {packet=JSON.parse(text);} catch {return;}
        if(!packet || typeof packet.op!=='string')return;
        if(isHost) {board.route(id,packet);return;}
        if(!ready && packet.op==='hello' && /^10\.77\.0\.(?:[2-9]|1[01])$/.test(packet.ip)){
          ready=true;status('已加入局域网 · 请进入本地 Wi-Fi');
          player.addEventListener('message',({data:m})=>{if(m.type==='wire')api.send(0,JSON.stringify(m.packet));});
          resolve(packet.ip);
        }else if(ready) player.postMessage({type:'packet',packet});
      };
      api.start(isHost,el('address').value.trim(),el('pin').value.trim());
    });
  }
  function showGuest(value){
    driving=value;
    guestCanvas.style.visibility=value?'visible':'hidden';
    swap.textContent=value?'返回玩家 · 自动陪练':'切到陪练席位';
    difficulty.hidden=value;
    guest.postMessage({type:'pilot',enabled:!value,difficulty:difficulty.value});
    status(value?'陪练席位 · 进入本地 Wi-Fi 加入玩家房间':'玩家席位 · 陪练等候进入对局');
  }
  function addBot(base) {
    let assistant;
    guest=new Worker('worker.js',{type:'module'});
    const ip=attach(guest,'bot');
    guestCanvas=document.createElement('canvas');
    guestCanvas.id='guest';
    guestCanvas.width=800;guestCanvas.height=480;
    el('wrap').append(guestCanvas);
    const off=guestCanvas.transferControlToOffscreen();
    swap.hidden=false; swap.disabled=true;
    difficulty.onchange=()=>{
      if(guestReady&&!driving)guest.postMessage({type:'pilot',enabled:true,difficulty:difficulty.value});
    };
    status('玩家席位 · 正在启动陪练');
    const touches=new Map();
    for(const [name,action] of [['pointerdown',1],['pointermove',2],['pointerup',0],['pointercancel',0]]) {
      guestCanvas.addEventListener(name,e=>{
        if(!driving)return;
        if(action===1){
          if(touches.size>=2)return;
          touches.set(e.pointerId,[...touches.values()].includes(0)?1:0);
          guestCanvas.setPointerCapture(e.pointerId);
        }
        if(!touches.has(e.pointerId))return;
        const rect=guestCanvas.getBoundingClientRect();
        guest.postMessage({type:'touch',id:touches.get(e.pointerId),action,
          x:Math.round(800*(e.clientX-rect.left)/rect.width),y:Math.round(480*(e.clientY-rect.top)/rect.height)});
        if(!action)touches.delete(e.pointerId);
      });
    }
    swap.onclick=()=>{
      if(!guestReady)return;
      assistant?.stop();
      for(const id of touches.values())guest.postMessage({type:'touch',id,action:0,x:-1,y:-1});
      touches.clear();showGuest(!driving);
    };
    guest.onmessage=({data:m})=>{
      if(m.type==='ready') {
        guestReady=true;swap.disabled=false;guest.postMessage({type:'resume-game'});showGuest(false);
        assistant=automate(guestCanvas,guest,()=>driving,text=>status(text));
        panel.dataset.bot='ready';
      }
      if(m.type==='pilot-state'&&!driving){
        if(m.active)assistant?.live();
        status(m.active?'玩家席位 · 陪练活动中':'玩家席位 · 陪练等候进入对局');
      }
      if(m.type==='fatal'||m.type==='save-error'){status('陪练 · '+m.text.split('\n')[0]);}
    };
    guest.onerror=e=>status('陪练启动失败 · '+e.message);
    document.addEventListener('visibilitychange',()=>guest.postMessage({type:'visibility',visible:!document.hidden}));
    guest.postMessage({type:'start',visible:!document.hidden,canvas:off,width:800,height:480,flags:0,assetBase:base,virtualIP:ip,practice:true},[off]);
  }
  function replaceOnline(base){
    const surface=el('screen');
    const read=reader(surface);
    const button=document.createElement('button');
    button.hidden=true;
    button.id='practice-entry';
    button.textContent=active==='join'||active==='host'?'局域网对战':'本地陪练 · BOT';
    button.style.cssText='position:fixed;z-index:9;border:1px solid #abb59f;background:#152120fa;color:#e5f6cc;font:bold 16px sans-serif;text-align:right;padding-right:4%;border-radius:4px';
    document.body.append(button);
    button.onclick=()=>{
      if(read()!=='multi')return;
      if(active==='solo'){
        active='practice';
        if(!addr)addr=attach(player,'player');
        player.postMessage({type:'local-link',ip:addr});
        panel.hidden=false;addBot(base);
      }
      const tap=action=>player.postMessage({type:'touch',x:668,y:194,id:0,action});
      tap(1);setTimeout(()=>tap(0),120);
      button.hidden=true;
    };
    let inMatch=false;
    player.addEventListener('message',({data:m})=>{
      if(m.type==='hudlayout')inMatch=m.rects.some(item=>item.name==='Thumbstick_camera');
    });
    setInterval(()=>{
      if(document.hidden||driving||inMatch||read()!=='multi'){button.hidden=true;return;}
      const r=surface.getBoundingClientRect();
      Object.assign(button.style,{left:(r.left+r.width*0.546)+'px',top:(r.top+r.height*0.210)+'px',width:r.width*0.454+'px',height:r.height*0.115+'px'});
      button.hidden=false;
    },260);
  }
  return {
    async prepare(){
      active=mode.value;
      if(active==='solo')return null;
      if(active!=='join' && !addr)addr=attach(player,'player');
      if(active==='practice')return addr;
      return connectNative(active==='host');
    },
    started(base){
      replaceOnline(base);
      if(active==='solo')return;
      panel.hidden=false;
      if(active==='practice')addBot(base);
    }
  };
}
