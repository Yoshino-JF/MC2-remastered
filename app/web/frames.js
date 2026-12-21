// One render ticket at a time. A watchdog may drive a frame without
// cancelling the outstanding worker vsync. A delayed vsync can still recover.
export class FrameClock {
  constructor(run,visible,notify,clock=globalThis,askDisplay=null) {
    this.run=run;this.visible=visible;this.notify=notify;this.clock=clock;
    this.askDisplay=askDisplay;this.pending=0;this.serial=0;
    this.next=0;this.ticket=0;this.armed=false;this.source='vsync';
    this.waitingForRaf=false;
  }
  requestWorker() {
    if(this.waitingForRaf)return;
    this.waitingForRaf=true;
    this.clock.requestAnimationFrame(()=>{
      this.waitingForRaf=false;
      this.fire('vsync');
    });
  }
  requestDisplay() {
    if(!this.askDisplay || this.pending || this.source==='vsync' || !this.visible())return;
    this.pending=++this.serial;
    this.askDisplay(this.pending);
  }
  pulse(id) {
    if(!this.pending || id!==this.pending)return;
    this.pending=0;
    if(this.source!=='vsync')this.fire('display');
  }
  schedule() {
    if(this.armed)return;
    this.armed=true;
    const c=this.clock,id=++this.ticket;
    this.requestWorker();
    this.requestDisplay();
    // The frame budget starts at the beginning of the previous render.
    // Scheduling a full period after expensive work throttles the game.
    const grace=this.source==='display'?3:0;
    const delay=!this.visible()?350:this.source==='vsync'?64:
      Math.max(0,Math.ceil(this.next-c.performance.now()+grace));
    this.timer=c.setTimeout(()=>{if(this.ticket===id)this.fire('timer');},delay);
  }
  fire(source) {
    if(!this.armed)return;
    const now=this.clock.performance.now();
    if(!this.visible()){
      this.next=0;
      this.disarm();
      if(source==='vsync')this.run(); // deliver pending pause
      else this.schedule();
      return;
    }
    // Delivery via the page has an extra message hop and a little more jitter.
    if(now+(source==='display'?2:1)<this.next){
      // Keep the same watchdog deadline on a high refresh display.
      if(source==='vsync')this.requestWorker();
      if(source==='display')this.requestDisplay();
      if(source==='timer'){this.disarm();this.schedule();}
      return;
    }
    this.disarm();
    if(source!==this.source){
      this.source=source;
      this.notify(source);
    }
    const period=1000/60;
    this.next=this.next===0 || now-this.next>period/2 ? now+period : this.next+period;
    // Request the next display tick before the render to overlap the work.
    this.requestDisplay();
    this.run();
  }
  disarm() {
    this.armed=false;
    this.clock.clearTimeout(this.timer);
  }
}

// Only requested when worker requestAnimationFrame stalls. The worker
// caps in-flight requests at one, even if the page itself stops responding.
export function attachDisplayRelay(worker,display=globalThis) {
  worker.addEventListener('message',({data:m})=>{
    if(m.type!=='clock-request')return;
    display.requestAnimationFrame(()=>worker.postMessage({type:'clock-pulse',id:m.id}));
  });
}

// During gameplay only, retain the newest position of a continuous drag.
// Never merge across a second finger, a press, a release or a pause.
export function queueEvent(queue,event,enabled) {
  const last=queue[queue.length-1];
  if(enabled && event.kind==='touch' && event.action===2 && event.x>=0 && event.y>=0 &&
     last?.kind==='touch' && last.action===2 && last.id===event.id &&
     last.x>=0 && last.y>=0 && last.straight===event.straight) {
    queue[queue.length-1]=event;return 1;
  }
  queue.push(event);return 0;
}

export class FrameProfile {
  constructor(send) {
    this.send=send;this.index=0;this.prev=null;this.finished=null;this.sampling=false;this.clear();
  }
  clear(){
    this.peakDetail=null;
    this.peakGap=0;this.peakInput=0;this.peakGame=0;this.peakHud=0;this.merged=0;this.longFrames=0;
    this.waitSum=0;this.waitCount=0;this.glSum=0;this.sampleTime=0;this.samples=0;
  }
  phase(stage) {this.send({type:'phase',stage,index:this.index});}
  begin(now,inputs) {
    this.index++;this.start=now;
    if(this.finished!==null){this.waitSum+=now-this.finished;this.waitCount++;}
    if(this.prev!==null)this.peakGap=Math.max(this.peakGap,now-this.prev);
    this.prev=now;
    if(inputs)this.phase('input');
  }
  counters(exp) {
    // One reusable output buffer. Guest memory can grow during a render.
    if(!this.bufferPtr)this.bufferPtr=exp.mc2_alloc(32);
    exp.mc2_stats(this.bufferPtr);
    if(this.view?.buffer!==exp.memory.buffer)this.view=new Uint32Array(exp.memory.buffer,this.bufferPtr,6);
    return this.view;
  }
  render(now,exp) {
    if(exp){
      const v=this.counters(exp);
      this.startOps=v[0]+v[1]*4294967296;
      this.startBytes=v[4];
    }
    this.peakInput=Math.max(this.peakInput,now-this.start);this.draw=now;
    this.sampling=(this.index-1)%12===0;
    this.phase('render');
  }
  hud(now,exp,draws) {
    if(exp && now-this.draw>=80 && now-this.draw>this.peakGame){
      const v=this.counters(exp);
      this.peakDetail={ops:v[0]+v[1]*4294967296-this.startOps,draws,bytes:(v[4]-this.startBytes)>>>0};
    }
    if(this.sampling){this.samples++;this.sampleTime+=now-this.draw;this.sampling=false;}
    this.peakGame=Math.max(this.peakGame,now-this.draw);this.ui=now;
    this.phase('hud');
  }
  finish(now) {
    this.finished=now;
    this.peakHud=Math.max(this.peakHud,now-this.ui);
    if(now-this.start>=50)this.longFrames++;
    this.phase('waiting');
  }
  stats() {
    const {peakGap,peakInput,peakGame,peakHud,merged,longFrames}=this;
    const timings={avgWait:this.waitSum/Math.max(1,this.waitCount),glSamples:this.samples,
      glWall:this.glSum/Math.max(1,this.samples),sampleGame:this.sampleTime/Math.max(1,this.samples)};
    if(this.peakDetail)timings.peakDetail=this.peakDetail;
    this.clear();
    return {peakGap,peakInput,peakGame,peakHud,merged,longFrames,...timings};
  }
}
