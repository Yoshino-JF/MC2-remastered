import {PracticeBot} from './bot.js';

// A single small readback from the local guest's 800 x 480 game surface.
// GL rows start at the bottom. Only horizontal position is used for steering.
const W=256,H=72,COLS=16,ROWS=6;
// Keep 24 seconds of coarse brightness patterns in RAM. A match requires
// three changing views in order, with a different scene between visits.
const HISTORY=150;
function difference(a,b) {
  let sum=0;
  for(let i=0;i<a.length;i++)sum+=Math.abs(a[i]-b[i]);
  return sum/a.length;
}
class RouteMemory {
  constructor() {
    this.views=Array.from({length:HISTORY},()=>new Uint8Array(COLS*ROWS));
    this.reset();
  }
  reset(){this.index=0;this.wait=0;}
  update(cells,obscured) {
    const t=this.index++,current=this.views[t%HISTORY];
    if(obscured) {
      current.fill(0);
      this.wait=Math.max(this.wait,2);
      return false;
    }
    let lo=255,hi=0;
    for(let i=0;i<cells.length;i++) {
      const v=current[i]=Math.round(cells[i]/48);
      lo=Math.min(lo,v); hi=Math.max(hi,v);
    }
    if(this.wait>0){this.wait--;return false;}
    if(t<18 || hi-lo<32)return false;
    const ago=n=>this.views[(t-n)%HISTORY];
    if(difference(current,ago(2))<6)return false;
    for(let lag=16;lag<=Math.min(t-2,HISTORY-3);lag++) {
      if(difference(current,ago(lag))>6 ||
         difference(ago(1),ago(lag+1))>6 ||
         difference(ago(2),ago(lag+2))>6)continue;
      if(difference(current,ago(Math.floor(lag/2)))<18)continue;
      this.wait=32;
      return true;
    }
    return false;
  }
}
export class FrameSense {
  constructor() {
    this.route=new RouteMemory();
    this.pixels=new Uint8Array(W*H*4);
    this.prev=new Uint16Array(COLS*ROWS);
    this.cells=new Uint16Array(COLS*ROWS);
    this.red=new Uint16Array(W/4);
    this.minY=new Uint8Array(W/4);
    this.maxY=new Uint8Array(W/4);
    this.reset();
  }
  reset() { this.primed=false; this.route.reset(); }
  sample(gl) {
    const {pixels,prev,cells,red,minY,maxY}=this;
    gl.readPixels(Math.floor((gl.drawingBufferWidth-W)/2),Math.floor((gl.drawingBufferHeight-H)/2),
      W,H,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
    cells.fill(0); red.fill(0); minY.fill(H); maxY.fill(0);
    for(let y=0;y<H;y+=2) {
      const row=Math.floor(y/12)*COLS;
      for(let x=0,i=y*W*4;x<W;x+=2,i+=8) {
        const r=pixels[i],g=pixels[i+1],b=pixels[i+2];
        cells[row+(x>>4)]+=(r+2*g+b)>>2;
        if(r>190 && g<75 && b<75) {
          const k=x>>2;
          red[k]++; minY[k]=Math.min(minY[k],y); maxY[k]=Math.max(maxY[k],y);
        }
      }
    }
    // Reject isolated flecks, tall scenery and wide overlays. A red patch
    // is only a hint; the controller requires confirmation over multiple ticks.
    let cue=null,nearest=Infinity;
    for(let i=0;i<red.length;) {
      if(!red[i]) { i++; continue; }
      let start=i,count=0,lo=H,hi=0;
      while(i<red.length && red[i]) {
        count+=red[i];lo=Math.min(lo,minY[i]);hi=Math.max(hi,maxY[i]);i++;
      }
      const span=i-start;
      if(count<6 || span<2 || span>12 || hi-lo<2 || hi-lo>32)continue;
      const x=(start+i)/red.length-1;
      if(Math.abs(x)<nearest) { nearest=Math.abs(x); cue={x}; }
    }
    let sum=0,changed=0,position=0;
    for(let i=0;i<cells.length;i++) {
      const d=Math.abs(cells[i]-prev[i])/48; // 8 x 6 samples per cell
      sum+=Math.min(32,d);
      if(d>16) { changed++; position+=(i%COLS+0.5)*2/COLS-1; }
    }
    const delta=this.primed?sum/cells.length:null;
    if(this.route.update(cells,!!cue))cue={revisit:true};
    else if(!cue && this.primed && changed>=3 && changed<=14)cue={motion:position/changed};
    this.primed=true;
    this.prev=cells;this.cells=prev;
    return {delta,cue};
  }
}

export function newPilot(gl,enqueue,report=m=>postMessage(m)) {
  const driver=new PracticeBot(enqueue),sense=new FrameSense();
  let last=-Infinity,active=false,enabled=false;
  function status(value) {
    if(value===active)return;
    active=value; report({type:'pilot-state',active});
  }
  function suspend() {
    driver.stop(); sense.reset(); last=-Infinity; status(false);
  }
  return {
    suspend,
    toggle(on,difficulty){
      enabled=on;
      if(!on || difficulty!==undefined)suspend();
      if(on && difficulty!==undefined)driver.setDifficulty(difficulty);
    },
    layout(rects){driver.layout(rects);if(!driver.ready)suspend();},
    frame(now,flags,visible,linked) {
      // Never throttle cancellation. A menu can appear between decision ticks.
      if(!enabled || !visible || !linked || !driver.ready || flags<0 || (flags&27) ||
          gl.drawingBufferWidth<W || gl.drawingBufferHeight<H || gl.isContextLost()) {
        if(active)suspend();
        return;
      }
      if(now-last<160)return;
      if(now-last>480 && active)suspend();
      last=now;
      const {delta,cue}=sense.sample(gl);
      status(driver.step(true,{},delta,cue));
    }
  };
}
