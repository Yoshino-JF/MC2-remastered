// Run from the project root. Exercise the actual private launch handler with synthetic cache data.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';

const html = readFileSync('tests/native/window-check.html', 'utf8');
const source = readFileSync('app/web/cache-lab.js', 'base64');
const {checkCachedLibrary} = await import('data:text/javascript;base64,' + source);
const script = html.match(/<script type="module">\s*import \{checkCachedLibrary\} from '\.\/cache-lab\.js';([\s\S]+?)<\/script>/)[1];
const mount = new Function('checkCachedLibrary','window','document','caches','location',script);
const library = new Blob([new Uint8Array(7931887)]);
for (const controls of [undefined,0,1,2,3,4]) for (const mode of ['missing','truncated','storageError','rejectPart','rejectBegin','busy','exception','ok']) {
  const ui = {start:{}, copy:{}, state:{}, choice:{}, controls:{setAttribute(k,v){this[k]=v;}}, clean:{}};
  let cleaned=0, option;
  let matches=0, bytes=0, begins=0, menus=0, cancels=0, copies=0;
  const storage = {async match(url, options) {
    matches++;
    assert.equal(url,'https://test.invalid/game/libsandstorm2.so');
    assert.equal(options.cacheName,'mc2-local-game-v1');
    if (mode==='storageError') throw new Error('storage unavailable');
    if (mode==='missing') return undefined;
    return {ok:true, blob:async()=>mode==='truncated'?library.slice(0,12):library};
  }};
  const bridge = {
    part(offset, data) {
      assert.equal(offset,bytes);
      bytes+=Buffer.from(data,'base64').length;
      return mode!=='rejectPart';
    },
    begin(){begins++;return mode!=='rejectBegin';},
    showMenu(value){menus++;option=value;if(mode==='exception')throw new Error('test');return mode!=='busy';},
    cancel(){cancels++;},copyLast(){copies++;}
  };
  if(controls!==undefined)bridge.clearTrial=()=>{cleaned++;return true;};
  mount(checkCachedLibrary,{RetroPreview:bridge},{getElementById:id=>ui[id]},storage,{href:'https://test.invalid/index.html'});
  assert.equal(ui.choice.hidden,controls===undefined);
  if(controls!==undefined){
    ui.controls.onclick();assert.equal(ui.controls['aria-pressed'],'true');
    for(let k=0;k<4;k++)ui.controls.onclick();
    assert.equal(ui.controls['aria-pressed'],'false');
    for(let k=0;k<controls;k++)ui.controls.onclick();
  }
  const pending = ui.start.onclick();
  assert.equal(ui.start.disabled,true);
  ui.controls.onclick();
  ui.clean.onclick();
  assert.equal(cleaned,0);
  await Promise.all([pending,ui.start.onclick()]);
  ui.copy.onclick();
  const complete = ['rejectBegin','busy','exception','ok'].includes(mode);
  assert.deepEqual([matches,begins,menus,cancels,copies,ui.start.disabled],
    [1,+complete,+(complete && mode!=='rejectBegin'),1,1,false],mode);
  assert.equal(bytes,complete?library.size:mode==='rejectPart'?24576:0,mode);
  assert.match(ui.state.textContent,({ok:/60 FPS/,busy:/正在退出/,exception:/启动失败/})[mode]??/没有匹配/,mode);
  if(menus)assert.equal(option,controls);
  ui.clean.onclick();
  assert.equal(cleaned,+(controls!==undefined));
}
console.log('PASS 48 isolated launches, five layouts, cleanup guard, duplicate tap, cancel and copy');
