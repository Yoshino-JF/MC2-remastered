// Only the local practice guest uses this controller. One tick is 160 ms.
const levels={
  easy:{delay:4,jitter:2,search:3},
  normal:{delay:2,jitter:2,search:6},
  hard:{delay:2,jitter:1,search:9}
};
export class PracticeBot {
  constructor(send, random = Math.random, difficulty='normal') {
    this.send=send; this.random=random; this.contacts=new Map();
    this.setDifficulty(difficulty);
  }
  setDifficulty(difficulty) {
    this.level=levels[difficulty==='easy'||difficulty==='hard'?difficulty:'normal'];
    this.stop();
  }
  layout(rects) {
    const b=new Map(rects.map(r=>[r.name,r]));
    this.move=b.get('move_dead_zone')||b.get('Thumbstick_move')||b.get('MoveThumbstickContainer');
    this.cam=b.get('Thumbstick_camera');
    this.fire=b.get('Fire')||b.get('fire');
    this.ready=!!(this.move && this.cam && this.fire);
    if(!this.ready) this.stop();
  }
  touch(id,action,x,y) {
    if(action===0) {
      if(!this.contacts.has(id))return;
      [x,y]=this.contacts.get(id);
      this.contacts.delete(id);
    } else {
      x=Math.max(0,Math.min(799,Math.round(x)));
      y=Math.max(0,Math.min(479,Math.round(y)));
      this.contacts.set(id,[x,y]);
    }
    this.send({type:'touch',id,action,x,y});
  }
  stop() {
    this.touch(0,0); this.touch(1,0);
    this.state='idle'; this.remaining=0; this.stale=0; this.escapeSide=0;
    this.centered=0; this.seen=0; this.missing=0; this.bursts=0;
    this.cooldown=0; this.hold=0; this.look=0; this.scanDelay=0;
    this.lastSide=0; this.tracked=0; this.lastTurn=0; this.pendingTurn=false;
  }
  walk(side,forward) {
    const m=this.move,x=(m.x0+m.x1)/2,y=(m.y0+m.y1)/2;
    const r=Math.max(12,0.30*Math.min(m.x1-m.x0,m.y1-m.y0));
    if(!this.contacts.has(0))this.touch(0,1,x,y);
    this.touch(0,2,x+r*side,y-r*forward);
  }
  // The guest has only one right-hand contact. Never drag a Fire press.
  release() {
    this.touch(1,0); this.look=0; this.hold=0;
  }
  pan(dx) {
    if(this.hold || this.look*dx<0 || Math.abs(this.look+dx)>86)this.release();
    if(!this.contacts.has(1))this.touch(1,1,this.cam.cx,this.cam.cy);
    this.look+=dx;
    this.touch(1,2,this.cam.cx+this.look,this.cam.cy);
  }
  patrol() {
    this.state='patrol'; this.remaining=14+Math.floor(this.random()*11);
    this.side=(this.random()-0.5)*0.72;
    this.stale=0; this.release();
  }
  navigate(delta,motion,revisit) {
    if(revisit && this.state==='scan')this.pendingTurn=true;
    if((this.state==='recover' || this.state==='detour') && !this.remaining) {
      this.state='commit'; this.remaining=6; this.release();
    } else if(this.state==='patrol') {
      this.stale=delta!=null && delta<2 ? this.stale+1 : 0;
      if(this.stale>=4) {
        this.state='recover'; this.remaining=4;
        this.escapeSide=this.escapeSide ? -this.escapeSide : (this.random()<0.5?-1:1);
        this.lastTurn=this.escapeSide;
        this.stale=0; this.release();
      } else if(revisit || this.pendingTurn) {
        // Try a different turn when a sequence of familiar views repeats.
        this.state='detour'; this.remaining=4;
        this.escapeSide=-this.lastTurn || (this.random()<0.5?-1:1);
        this.lastTurn=this.escapeSide;
        this.release();
        this.pendingTurn=false;
      } else if(!this.remaining || (this.scanDelay===0 && Math.abs(motion)>0.22)) {
        this.state='scan'; this.remaining=3; this.scanDelay=10;
        this.turn=Math.sign(motion)||(this.random()<0.5?-1:1);
        this.lastTurn=this.turn;
      }
    } else if(!this.remaining) this.patrol();
    this.remaining--;
    switch(this.state) {
      case 'detour':
        this.walk(this.escapeSide*0.6,0.65);
        this.pan(this.escapeSide*18);
        break;
      case 'recover':
        this.walk(this.escapeSide*0.88,-0.46);
        this.pan(this.escapeSide*20);
        break;
      case 'commit': this.walk(this.escapeSide*0.26,1);break;
      case 'scan': this.walk(0,0.7);this.pan(this.turn*11);break;
      default: this.walk(this.side,1);
    }
  }
  lost(delta,cue,visible) {
    this.centered=0;
    if(this.state==='observe' || this.state==='engage') {
      this.release();
      if(!visible && this.tracked>=2) {
        this.state='search'; this.remaining=this.level.search;
      } else this.patrol();
    }
    this.tracked=0;
    if(this.state==='search') {
      // No interaction from memory. Briefly inspect the last visible side.
      if(!visible && this.remaining>0) {
        this.walk(0.25*this.lastSide,0.65);
        if(this.remaining<this.level.search && this.lastSide)this.pan(this.lastSide*7);
        this.remaining--;
        return;
      }
      this.patrol();
    }
    this.navigate(delta,cue?.motion??0,cue?.revisit);
  }
  step(enabled,st,sceneDelta,cue=null) {
    if(!enabled || !st || st.paused || st.cutscene || st.loadout || st.qte || !this.ready) {
      this.stop(); return false;
    }
    if(this.cooldown>0)this.cooldown--;
    if(this.scanDelay>0)this.scanDelay--;
    const visible=Number.isFinite(cue?.x) && Math.abs(cue.x)<=1;
    if(visible) { this.missing=0; this.seen++; }
    else if(++this.missing>=3) { this.bursts=0; this.seen=0; }
    // Persistent decorations cannot keep the guest turning or firing forever.
    if(!visible || this.seen>12 || (this.bursts>=2 && !this.hold)) {
      this.lost(sceneDelta,cue,visible);
      return true;
    }
    if(this.state!=='observe' && this.state!=='engage') {
      this.release(); this.stale=0; this.pendingTurn=false;
      this.dodge=this.random()<0.5?-1:1;
      this.delay=this.level.delay+Math.floor(this.random()*this.level.jitter);
      this.lastSide=0;
    }
    this.tracked++;
    this.walk(this.dodge*0.4,0.28);
    if(Math.abs(cue.x)>0.12) {
      this.state='observe'; this.centered=0;
      this.lastSide=Math.sign(cue.x);
      this.pan(Math.sign(cue.x)*(4+Math.abs(cue.x)*14));
    } else {
      this.centered++;
      if(this.look)this.release();
      if(this.hold) {
        if(--this.hold===0) { this.release(); this.cooldown=3; }
      } else if(this.centered>=this.delay && !this.cooldown) {
        this.touch(1,1,this.fire.cx,this.fire.cy);
        this.hold=2; this.bursts++; this.state='engage';
      } else this.state='observe';
    }
    return true;
  }
}
