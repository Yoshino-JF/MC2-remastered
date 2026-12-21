import fs from 'node:fs';
import path from 'node:path';
const dir=process.argv[2];
const get=name=>fs.readFileSync(path.join(dir,name),'utf8').replaceAll('\r\n','\n');
const put=(name,s)=>fs.writeFileSync(path.join(dir,name),s);
function edit(text, before, after) {
  if(!text.includes(before))throw Error('Upstream changed: '+before.slice(0,60));
  return text.replace(before,()=>after);
}
function section(text,from,to,replacement){
  const a=text.indexOf(from),b=text.indexOf(to,a+1);
  if(a<0||b<0)throw Error('Upstream section missing: '+from);
  return text.slice(0,a)+replacement+text.slice(b);
}
for (const name of ['room','bot','session','pilot','lobby','diagnostics','preload','frames','hot'])fs.copyFileSync('app/web/'+name+'.js',path.join(dir,name+'.js'));
let worker=get('worker.js');
fs.copyFileSync('app/web/touch-layout.js',path.join(dir,'touch-layout.js'));
worker=edit(worker,'const imports = {\n  env: {','const imports = {\n  env: { ...hot,');
worker=edit(worker,'fetch("mc2engine.wasm")','fetch(useHot ? "mc2hot.wasm" : "mc2engine.wasm")');
worker=edit(worker,'async function start(msg) {','async function start(msg) {\n  useHot=!!msg.hot && !msg.practice && !msg.virtualIP;');
// MC2 1.0.5 uses language 7 for Simplified Chinese. Keep the automated
// second seat in the locale used to calibrate its screen reader.
worker=edit(worker,'case "GetPhoneLanguage": return "i:0";',
  'case "GetPhoneLanguage": return self.botSeat ? "i:0" : "i:7";');
worker=edit(worker,'  const totalArchiveBytes = archives.reduce((sum, [, size]) => sum + size, 0);',`
  const plan=extraPlan(manifest,msg.preload===true && !msg.practice && !msg.virtualIP);
  const totalArchiveBytes=archives.reduce((sum,[,size])=>sum+size,plan.bytes);`);
worker=edit(worker,'  await loadSaves();',`  await loadExtras(plan,residentArchives,assetUrl,waitUntilVisible,
    bytes=>postMessage({type:'preparation',progress:(loadedArchiveBytes+bytes)/totalArchiveBytes}));
  postMessage({type:'residency',count:residentArchives.size,bytes:plan.bytes});
  await loadSaves();`);
worker=edit(worker,'  x.send();',`  const started=performance.now();
  postMessage({type:'read-start',bytes:len,total:size});
  try { x.send(); }
  finally { postMessage({type:'read-end',elapsed:performance.now()-started,status:x.status}); }`);
worker=edit(worker,'function persist(path, data) {\n  if (!db) return;',`let saveSequence=0;
function persist(path, data) {
  const seq=++saveSequence, bytes=data?.length||0;
  const note=(phase,reason)=>{if(!self.botSeat)postMessage({type:'storage',seq,phase,bytes,reason});};
  if(!db){note('unavailable');return;}
  note('begin');`);
worker=edit(worker,'    tx.onabort = tx.onerror = () => postMessage({ type: "save-error"',`    tx.oncomplete=()=>note('commit');
    tx.onabort=()=>note('abort',tx.error?.name);
    tx.addEventListener('abort',()=>postMessage({type:'save-error',text:'Save transaction aborted'}));
    tx.onerror = () => postMessage({ type: "save-error"`);
worker=edit(worker,'    postMessage({ type: "save-error", text: `Could not save game progress:', '    note("throw",e.name);\n    postMessage({ type: "save-error", text: `Could not save game progress:');
worker=edit(worker,'  const gl = canvas.getContext(',`  for(const kind of ['lost','restored'])canvas.addEventListener('webglcontext'+kind,()=>postMessage({type:'context-'+kind}));
  const gl = canvas.getContext(`);
worker=edit(worker,'let firstDrawReported = false;', 'let firstDrawReported = false, inputCount=0;');
worker=edit(worker,'        if (ev.id === 0)', '        inputCount++;\n        if (ev.id === 0)');
worker=edit(worker,'postMessage({ type: "stats", fps:', 'postMessage({ type: "stats", ...profile?.stats(), ...(useHot?hot.stats():{}), inputs:inputCount, fps:');
worker=edit(worker,'  gameW = width;',`  if(!msg.practice && !msg.virtualIP) {
    profile=new FrameProfile(m=>postMessage(m));
    if(msg.smooth)clock=new FrameClock(frame,()=>pageVisible,source=>postMessage({type:'pacing',source}),
      globalThis,id=>postMessage({type:'clock-request',id}));
    postMessage({type:'pacing',source:clock?'vsync':'default'});
  }
  gameW = width;`);
worker=edit(worker,'js_gl: (id, args) => gles.call(id, args),',`js_gl: (id, args) => {
      if(!profile?.sampling)return gles.call(id,args);
      const start=performance.now();
      try { return gles.call(id,args); }
      finally { profile.glSum+=performance.now()-start; }
    },`);
worker=edit(worker,'    for (const ev of queue.splice(0)) {',`    profile?.begin(performance.now(),queue.length);
    for (const ev of queue.splice(0)) {`);
worker=edit(worker,'    gles.drawCalls = 0;',`    profile?.render(t,exp);
    gles.drawCalls = 0;`);
worker=edit(worker,'    busy += performance.now() - t;',`    const rendered=performance.now();
    busy += rendered-t;
    profile?.hud(rendered,exp,gles.drawCalls);`);
worker=edit(worker,'    if (t - lastStat > 1000) {',`    const end=performance.now();
    profile?.finish(end);
    if (end - lastStat > 1000) {`);
worker=edit(worker,'(t - lastStat), busy:','(end - lastStat), busy:');
worker=edit(worker,'busy = 0; lastStat = t;', 'busy = 0; lastStat = end;');
worker=edit(worker,'queue.push({ kind: m.type, ...m }); break;',`{
      const inPlay=clock && gameState>=0 && !(gameState&27) && playing && pageVisible;
      const merged=queueEvent(queue,{kind:m.type,...m},inPlay);
      if(profile)profile.merged+=merged;
      break;
    }`);
worker=worker.replaceAll('requestAnimationFrame(frame);','scheduleFrame();');
worker=section(worker,'  // All missions selectable','  log(`boot took','');
worker=section(worker,'  if (msg.room) {','  if (msg.assetBase)',`
  if(msg.virtualIP)connectLocal(msg.virtualIP);
  if(msg.practice) self.botSeat=true;
`);
worker=edit(worker,'  gles = new GLES(',`  if(msg.practice) pilot=newPilot(gl,m=>queue.push({kind:'touch',...m}));
  gles = new GLES(`);
// The optional engine accepts zero for the standard 800x480 phone probe.
// Never send that sentinel to the unmodified engine.
worker=edit(worker,'  gameW = width;',`  quickHud=useHot && !!clock && msg.phone && width===800 && height===480;
  gameW = width;`);
worker=edit(worker,'  const rects = sig ? hudScan(12) : [];',`  const rects = sig ? (quickHud ? hudScan(0) : hudScan(clock?40:12)) : [];
  playing=rects.some(r=>r.name==='move_dead_zone'||r.name==='Thumbstick_move'||r.name==='MoveThumbstickContainer');
  pilot?.layout(rects);`);
worker=edit(worker,'    trackHud();',`    trackHud();
    pilot?.frame(performance.now(), gameState, pageVisible, linked);`);
worker=edit(worker,'  switch (m.type) {\n    case "visibility":',`  switch (m.type) {
    case 'clock-pulse': clock?.pulse(m.id);break;
    case 'local-link': connectLocal(m.ip);break;
    case 'packet':
      if (m.packet.op==='data' && network.sockets.has(m.packet.fd)) linked=true;
      try { network.receive(m.packet); } catch { log('Discarded malformed room message'); }
      break;
    case 'lost':
      linked=false; network.online=false; pilot?.suspend();
      for(const s of network.sockets.values()){s.error=104;s.eof=true;}
      break;
    case 'pilot': pilot?.toggle(m.enabled,m.difficulty);break;
    case "visibility": if(!m.visible)pilot?.suspend();`);
put('worker.js',`import {newPilot} from './pilot.js';
import {extraPlan,loadExtras} from './preload.js';
import {hotHost} from './hot.js';
const hot=hotHost(()=>exp.memory);
let useHot=false,quickHud=false;
import {FrameClock,FrameProfile,queueEvent} from './frames.js';
let clock,profile,playing=false;
function scheduleFrame(){if(clock)clock.schedule();else requestAnimationFrame(frame);}
let pilot,linked=false;
function connectLocal(ip){
  network.ip=ip;network.online=true;
  network.emit=packet=>{if(!network.online)return false;postMessage({type:'wire',packet});return true;};
}
`+worker);
put('saves.js',edit(get('saves.js'),"indexedDB.open('mc2-saves', 1)","indexedDB.open(self.botSeat ? 'mc2-practice-seat-v1' : 'mc2-saves', 1)"));
let network=section(get('network.js'),'  async open(','  receive(m)',"  emit() {return false;}\n");
put('network.js',network);
let main=get('main.js');
main=edit(main,'const worker = new Worker("worker.js", { type: "module" });',`import {setupSession} from './session.js';
const worker = new Worker("worker.js", { type: "module" });
import {attachDiagnostics} from './diagnostics.js';
import {attachDisplayRelay} from './frames.js';
attachDisplayRelay(worker);
const diagnostics=attachDiagnostics(worker);
import {setupTouchLayout} from './touch-layout.js';
const touchLayout=setupTouchLayout(canvas,worker);
const session = setupSession(worker);`);
main=edit(main,'      controls.setGameState(m);','      controls.setGameState(m);\n      touchLayout.state(m);');
main=edit(main,'      controls.setLayout(m.rects);','      controls.setLayout(m.rects);\n      touchLayout.layout(m.rects);');
main=edit(main,'    worker.postMessage({ type: "touch", action, x, y, id, straight });',
  '    [x,y]=touchLayout.touch(action,x,y,id);\n    worker.postMessage({ type: "touch", action, x, y, id, straight });');
main=edit(main,'  let intro;','  let intro,virtualIP;');
main=edit(main,'      intro = await prepareIntro();\n    }','      intro = await prepareIntro();\n    }\n    virtualIP=await session.prepare();');
main=section(main,'flags, unlockAll:','}, [off]);',`flags, virtualIP, assetBase: assetBase.href,
    phone:touchHud,
    smooth:document.getElementById('mode').value==='solo' && document.getElementById('smooth').checked,
    hot:document.getElementById('mode').value==='solo' && document.getElementById('hot').checked,
    preload:document.getElementById('mode').value==='solo' && document.getElementById('preload').checked `);
main=edit(main,'  worker.postMessage({ type: "start", visible:',`  touchLayout.start(document.getElementById('mode').value==='solo' && touchHud && W===800 && H===480);
  worker.postMessage({ type: "start", visible:`);
main=edit(main,'    gameStarted = true;', '    gameStarted = true;\n    diagnostics.begin();\n    session.started(assetBase.href);');
put('main.js',main);
let html=get('index.html');
html=edit(html,'<button id="start">',`<div class="modes">
<select id="mode" aria-label="游玩模式"><option value="solo">单人战役</option><option value="practice">本地陪练 · 1 对 1 实验版</option><option value="host">局域网 · 建房</option><option value="join">局域网 · 加入</option></select>
<div id="join" hidden><input id="address" inputmode="decimal" placeholder="房主 Wi-Fi 地址" maxlength="15" aria-label="房主地址"><input id="pin" inputmode="numeric" placeholder="6 位房间码" maxlength="6" aria-label="房间码"></div>
<div id="mode-info"></div>
<div id="preload-row"><label><input type="checkbox" id="preload" checked>战役预加载（约多用 168 MiB 内存）</label>
<label><input type="checkbox" id="smooth" checked>平稳模式 · 最高 60 FPS</label>
<label><input type="checkbox" id="hot">热点指令转译 · 实验性</label>
<div id="pad-row"><label><input type="checkbox" id="pad-enable"><span id="pad-summary">原版按键</span></label><button type="button" id="pad-edit">编辑按键</button></div></div>
<button type="button" id="last-report" hidden>导出上局日志</button></div><button id="start">`);
html=edit(html,'</head>',`<style>
#setup #preload-row label{display:flex;align-items:center;gap:5px;font-size:12px;color:#d8e2d0;margin-top:6px;cursor:pointer}
#preload,#smooth,#hot{accent-color:#d7ed9e}
#last-report,#stall-report{padding:7px 10px;font:inherit;border-radius:5px;color:#d3edc5;border:1px solid #63795e;background:#182018;margin-top:6px}
#stall-report{position:fixed;z-index:30;left:50%;top:12%;transform:translateX(-50%);font-size:14px}
#setup{padding:14px 18px;gap:9px;max-height:94vh}#setup strong{font-size:16px}#game-files{gap:6px}
#mode,#join input,#swap,#difficulty{background:#242923;color:#e7f2db;border:1px solid #586350;border-radius:5px;font:inherit;padding:8px;box-sizing:border-box}
#mode{width:100%}#join:not([hidden]){display:flex;gap:8px;margin-top:7px}#join input{min-width:0;width:60%}#join #pin{width:40%}
#mode-info{margin-top:6px;line-height:1.4;color:#c5cabc;font-size:12px}#status{z-index:21;pointer-events:none;top:14%;max-height:24vh}
#session{position:fixed;top:max(4px,env(safe-area-inset-top));left:50%;transform:translateX(-50%);font-size:11px;z-index:12;white-space:nowrap;background:#0b130ed9;border-radius:6px;color:#e4f2db;padding:4px 7px}
#swap,#difficulty{margin-left:6px;padding:6px}#guest{position:absolute;z-index:4;width:min(100vw,166.66667vh);height:auto;touch-action:none;visibility:hidden}
@media(max-height:450px) and (min-width:620px){#setup{width:min(90vw,760px);grid-template-columns:1fr 1fr;column-gap:18px;align-items:center}#setup strong,#game-file-status,#game-files,#replace-files{grid-column:1}#setup .modes{grid-column:2;grid-row:1/4}#start{grid-column:2;grid-row:4}}
</style></head>`);
html=edit(html,'</head>','<style>'+fs.readFileSync('app/web/touch-layout.css','utf8')+'</style></head>');
html=edit(html,'</body>',fs.readFileSync('app/web/touch-editor.html','utf8')+'</body>');
put('index.html',edit(html,'<body>',`<body><div id="session" hidden><span id="session-info"></span>
<select hidden id="difficulty" aria-label="陪练难度"><option value="easy">简单</option><option value="normal" selected>普通</option><option value="hard">困难</option></select>
<button hidden id="swap">切到陪练席位</button></div>`));
if(/unlock_multiplayer|max-wifi-rank|mc2_unlock_all|default.*-v1/.test(worker)||network.includes('WebSocket')||main.includes('RELAY_URL'))throw Error('Unexpected unlock or public relay path');
// Translate only our local runtime UI. Imported archives and saves stay untouched.
const locale=JSON.parse(fs.readFileSync('app/zh-CN.json','utf8'));
for(const [file,labels] of Object.entries(locale)){
  let text=get(file);
  for(const [english,chinese] of Object.entries(labels)){
    if(!text.includes(english))throw Error('Missing localization key in '+file+' '+english);
    text=text.replaceAll(english,()=>chinese);
  }
  put(file,text);
}
