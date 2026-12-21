// Diagnostic history lives outside the gameplay worker, so a blocked frame
// cannot prevent a stall report. Only allowlisted numbers and labels leave JS.
const round=n=>Number.isFinite(n)?Math.round(n):0;
function fault(text) {
  const types=['QuotaExceededError','InvalidStateError','AbortError','DataError',
    'RangeError','TypeError','SecurityError','RuntimeError','out of bounds',
    'unreachable','WebGL','frame failed','touch failed','memory','storage'];
  const detail=String(text||'');
  const code=detail.match(/(?:0x[0-9a-f]{4,12}|wasm-function\[\d{1,7}\])/i);
  return (types.find(t=>detail.includes(t))||'unknown')+(code?' '+code[0]:'');
}
export class Trace {
  constructor(write,alert) {
    this.write=write;this.alert=alert;this.lines=[];this.running=false;
    this.visible=true;this.stalled=false;this.failed=false;
    this.pendingRead=null;this.reads=0;this.worst=0;this.resident=0;
    this.stage=null;this.source='default';
    this.counts={vsync:0,display:0,timer:0,default:0};
    this.worstFrames=[];
  }
  mark(t,line) {
    this.lines.push(round(t)+'ms '+line);
    const summary=this.worstFrames.length?'longest_game_ms '+this.worstFrames.map(f=>f.t+'ms='+f.ms+f.detail).join(' ')+'\n':'';
    while(this.lines.length+(summary?1:0)>100 || summary.length+this.lines.join('\n').length>23000)this.lines.shift();
    try { this.write(summary+this.lines.join('\n')); } catch { /* never stop the game */ }
  }
  begin(t) {
    this.running=true;this.last=t;this.mark(t,'resume');
  }
  visibility(t,visible) {
    if(!this.running)return;
    this.visible=visible;this.last=t;this.mark(t,visible?'foreground':'background');
  }
  check(t) {
    if(!this.running||!this.visible||this.failed||this.stalled||t-this.last<6000)return;
    this.stalled=true;
    const pending=this.pendingRead;
    if(this.stage)this.mark(t,'last_stage='+this.stage.name+' frame='+this.stage.index+
      ' age_ms='+round(t-this.stage.time)+' clock='+this.source);
    this.mark(t,'heartbeat missing '+round(t-this.last)+'ms'+(pending?
      ' read pending_ms='+round(t-pending.since)+' request='+pending.bytes+' file_size='+pending.total:
      ' no pending sync read'));
    this.alert(true);
  }
  event(t,m) {
    switch(m.type) {
      case 'phase':
        if(m.stage==='waiting')this.counts[this.source]++;
        if(['input','render','hud','waiting'].includes(m.stage))
          this.stage={name:m.stage,index:round(m.index),time:t};
        break;
      case 'pacing':
        if(['vsync','display','timer','default'].includes(m.source)){
          // A relay tick can alternate with a deadline timer. Persist the
          // mix once per stats window, never write a full report per switch.
          this.source=m.source;
        }
        break;
      case 'residency':
        this.resident=round(m.count);
        this.mark(t,'resident='+this.resident+' extra_bytes='+round(m.bytes));break;
      case 'read-start':
        this.pendingRead={since:t,bytes:round(m.bytes),total:round(m.total)};break;
      case 'read-end':
        this.pendingRead=null;this.reads++;
        this.worst=Math.max(this.worst,round(m.elapsed));
        if(m.elapsed>=250 || (m.status!==200 && m.status!==206))
          this.mark(t,'sync read ms='+round(m.elapsed)+' status='+round(m.status));
        break;
      case 'stats':
        this.last=t;
        if(m.peakGame>=80){
          const d=m.peakDetail;
          const detail=d?'(ops='+round(d.ops)+',draws='+round(d.draws)+',read_bytes='+round(d.bytes)+')':'';
          this.worstFrames.push({t:round(t),ms:round(m.peakGame),detail});
          this.worstFrames.sort((a,b)=>b.ms-a.ms);
          this.worstFrames.length=Math.min(this.worstFrames.length,8);
        }
        if(this.stalled && !this.failed) {
          this.stalled=false;this.mark(t,'heartbeat recovered');this.alert(false);
        }
        this.mark(t,'fps='+round(m.fps)+' busy_ms='+round(m.busy)+' heap_kib='+round(m.heap/1024)+
          ' draws='+round(m.draws)+' instructions='+round(m.icount)+' inputs='+round(m.inputs)+
          ' resident='+this.resident+' sync_reads='+this.reads+' peak_read_ms='+this.worst+
          ' gap_ms='+round(m.peakGap)+' input_ms='+round(m.peakInput)+' game_ms='+round(m.peakGame)+
          (m.avgWait===undefined?'':' wait_ms='+round(m.avgWait))+
          (m.glSamples?' gl_ms='+round(m.glWall)+' sample_ms='+round(m.sampleGame)+' gl_n='+round(m.glSamples):'')+
          ' hud_ms='+round(m.peakHud)+' slow='+round(m.longFrames)+' merged='+round(m.merged)+' clock='+this.source+
          (this.source==='default'?'':' vsync_n='+this.counts.vsync+' display_n='+this.counts.display+' timer_n='+this.counts.timer)+
          (m.hotBlocks===undefined?' jit=off':' jit='+round(m.hotBlocks)+' jit_ops='+round(m.hotOps)+
            ' jit_back='+round(m.hotFallbacks)+' jit_reject='+round(m.hotRejected)+' jit_ms='+round(m.hotMs)+
            ' jit_reuse='+round(m.hotReuse)+' jit_cap='+round(m.hotCapped)));
        this.reads=0;this.worst=0;this.counts={vsync:0,display:0,timer:0,default:0};
        break;
      case 'gamestate':
        this.mark(t,'state pause='+Number(!!m.paused)+' scene='+Number(!!m.cutscene)+
          ' qte='+Number(!!m.qte)+' loadout='+Number(!!m.loadout));break;
      case 'storage':
        if(['begin','commit','abort','throw','unavailable'].includes(m.phase))
          this.mark(t,'save #'+round(m.seq)+' '+m.phase+' bytes='+round(m.bytes)+
            (m.reason?' '+fault(m.reason):''));
        break;
      case 'context-lost':case 'context-restored':case 'ready':case 'save-error':
        this.mark(t,m.type+(m.text?' '+fault(m.text):''));
        if(m.type==='context-lost'||m.type==='save-error')this.alert(true);
        break;
      case 'worker-error':case 'fatal':case 'exit':
        this.failed=true;this.mark(t,m.type+' '+fault(m.text));this.alert(true);break;
    }
  }
}

export function attachDiagnostics(worker) {
  const bridge=globalThis.Mc2Report;
  if(!bridge)return {begin(){}};
  const now=()=>performance.now();
  const home=document.getElementById('last-report');
  home.hidden=false;home.onclick=()=>bridge.exportLast();
  const live=document.createElement('button');
  live.id='stall-report';live.hidden=true;live.textContent='导出运行日志';
  live.onclick=()=>bridge.exportLast();
  document.body.append(live);
  const trace=new Trace(text=>bridge.record(text),show=>{live.hidden=!show;});
  worker.addEventListener('message',e=>trace.event(now(),e.data));
  worker.addEventListener('error',e=>trace.event(now(),{type:'worker-error',text:e.message}));
  document.addEventListener('visibilitychange',()=>trace.visibility(now(),!document.hidden));
  setInterval(()=>trace.check(now()),1000);
  return {begin(){trace.begin(now());}};
}
