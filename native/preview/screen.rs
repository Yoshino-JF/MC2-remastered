//! The live session uses its own profile. No access to WebView saves or network.
use crate::profile::Profile;
use std::ffi::{c_char,CStr,CString};
use crate::{Emu,bridge::Engine,hle,mem::{Memory,GUEST_SIZE},platform::{Platform,JValue}};
use std::{collections::HashMap,cell::{Cell,RefCell},rc::Rc,ffi::c_void};
use std::time::Instant;
extern "C" {
    fn preview_size(ctx:*mut c_void,w:*mut u32,h:*mut u32);
    fn preview_profile(ctx:*mut c_void)->*const c_char;
    fn preview_status(ctx:*mut c_void,msg:*const c_char);
    fn rd_audio_new()->*mut c_void;
    fn rd_audio_drop(m:*mut c_void);
    fn rd_audio_suspend(m:*mut c_void,paused:i32);
    fn rd_audio_cmd(m:*mut c_void,op:*const c_char,id:i32,arg:i32,gain:f32,bytes:*const u8,len:i32)->i32;
    fn rd_audio_tick(m:*mut c_void,frames:u32);
    fn rd_audio_stats(m:*mut c_void,dst:*mut c_char,len:i32);
    fn preview_gl(ctx:*mut c_void,name:*const u8,n:usize,mem:*mut u8,args:*const u32)->u32;
    fn preview_finish(ctx:*mut c_void,frame:u32)->i32;
    fn preview_next(ctx:*mut c_void,frame:u32,clock:*mut u32,packet:*mut u64,drop_guard:u32)->i32;
    fn preview_resume(ctx:*mut c_void)->i32;
}
#[derive(Default)]
struct Status {
    clock:Cell<u32>, start:Cell<Option<Instant>>, read:Cell<usize>, miss:RefCell<Option<String>>,
    cues:RefCell<CueTimes>,
    #[cfg(windows)] rate_test:bool,
    fixed:Cell<bool>, polls:Cell<u32>,
    extra:Cell<u32>,
}
// Observe requests, not decoder completion: the device audio buffer adds latency.
#[derive(Default)]
struct CueTimes {
    origin:Option<u64>, voice:Option<u64>, reload:Option<u64>, last_line:Option<u64>,
    first_shot:Option<u64>, last_shot:u64, shots:u32, longest:u32, span:u64,
}
impl CueTimes {
    fn mark(&mut self,op:&str,file:&str,now:u64){
        if op=="loadMusic" && file=="mus_oilrig_idle.ogg" {
            *self=Self{origin:Some(now),..Default::default()};
        }
        if op!="playSound" {return}
        if let Some(base)=self.origin {
            let dt=now.saturating_sub(base);
            match file {
                "CIN_L02_C01_01_LEWIS.ogg"=>{self.voice.get_or_insert(dt);}
                "lvl_M16_reload.ogg"=>{self.reload.get_or_insert(dt);}
                "CIN_L02_C01_06_LEWIS.ogg"=>{self.last_line.get_or_insert(dt);}
                _=>{}
            }
        }
        if file=="lvl_M16_shoot.ogg" {
            if now.saturating_sub(self.last_shot)>250 {self.first_shot=None;self.shots=0;}
            self.last_shot=now;
            let start=*self.first_shot.get_or_insert(now);
            self.shots+=1;
            if self.shots>self.longest {self.longest=self.shots;self.span=now.saturating_sub(start);}
        }
    }
    fn summary(&self)->String{
        let mut s=String::new();
        if self.origin.is_some(){
            let ms=|v:Option<u64>|v.map_or_else(||"-".into(),|n|n.to_string());
            s=format!("\noilMs voice={} reload={} line6={}",ms(self.voice),ms(self.reload),ms(self.last_line));
        }
        if self.longest>1 {s.push_str(&format!(" M16cues={} spanMs={}",self.longest,self.span));}
        s
    }
}
struct Screen {
    // The synchronous JNI call holds the mapped buffer alive until Emu is dropped.
    // Platform is boxed as 'static, so keep the raw slice scoped to this host.
    ctx:*mut c_void, pack:*const [u8], state:Rc<Status>,
    rows:HashMap<String,Vec<(usize,usize,usize,usize)>>,
    saves:Rc<RefCell<Profile>>, audio:*mut c_void,
}
impl Drop for Screen {fn drop(&mut self){unsafe{rd_audio_drop(self.audio)}}}
impl Platform for Screen {
    fn log(&mut self,msg:&str){
        #[cfg(windows)]
        if msg.contains("unimplemented") || msg.contains("fatal") {eprintln!("{}",msg);}
        let _=msg;
    }
    fn now_ms(&mut self)->f64{
        // Loading can spin inside one call. Use the same bounded-rate poll
        // clock as scripted playback, carrying any excess into the next tick.
        if self.state.fixed.get() {
            let polls=self.state.polls.get()+1;
            self.state.polls.set(polls);
            let stride=if self.state.clock.get()<25000 {4} else {128};
            if polls%stride==0 {self.state.extra.set(self.state.extra.get()+1);}
            return (self.state.clock.get()+self.state.extra.get()) as f64
        }
        // Normal live mode uses elapsed time, excluding background pauses.
        self.state.clock.get() as f64 + self.state.start.get()
            .map_or(0.,|t|t.elapsed().as_secs_f64()*1000.)
    }
    fn wall_time(&mut self)->f64{1700000000.+self.now_ms()/1000.}
    fn file_size(&mut self,key:&str)->Option<u64>{
        self.rows.get(key).map(|r|r[0].0 as u64)
    }
    fn file_read(&mut self,key:&str,off:u64,dst:&mut[u8])->usize{
        let p=off as usize;
        if let Some(rows)=self.rows.get(key){
            for &(_,start,len,pos) in rows {
                if p>=start && p.saturating_add(dst.len())<=start+len {
                    let a=pos+p-start;
                    let bytes=unsafe { &*self.pack };
                    dst.copy_from_slice(&bytes[a..a+dst.len()]);
                    self.state.read.set(self.state.read.get()+dst.len());
                    return dst.len()
                }
            }
        }
        self.state.miss.borrow_mut().get_or_insert_with(||format!("range {key} {off} {}",dst.len()));
        0
    }
    fn save_load(&mut self,p:&str)->Option<Vec<u8>>{self.saves.borrow_mut().load(p)}
    fn save_store(&mut self,p:&str,b:&[u8]){
        #[cfg(windows)]
        if self.state.rate_test {eprintln!("STAMP {} {} save {p} {}",self.state.clock.get(),self.state.extra.get(),b.len());}
        self.saves.borrow_mut().store(p,b);
    }
    fn save_delete(&mut self,p:&str){self.saves.borrow_mut().delete(p);}
    fn gl(&mut self,m:&mut Memory,id:u32,a:&[u32])->u32{
        let name=hle::gl::GL_FUNCS.get(id as usize).copied().unwrap_or("unhandled");
        let mut args=[0;12];
        args[..a.len()].copy_from_slice(a);
        unsafe{preview_gl(self.ctx,name.as_ptr(),name.len(),m.slice_mut(0,GUEST_SIZE).as_mut_ptr(),args.as_ptr())}
    }
    fn java_call(&mut self,_:&str,n:&str,_:&str,a:&[JValue])->JValue{
        match n {
            "GetPhoneLanguage"=>JValue::Int(7),
            "getManufacture"|"isWifiEnabled"|"GetNumPlaylists"|"DisablePlaylist"=>JValue::Int(0),
            _ if n.contains("Sound")||n.contains("Music")||matches!(n,"isMediaPlaying"|"setVolume")=>{
                let id=a.first().map_or(0,JValue::as_i32);
                let arg=a.get(1).map_or(0,JValue::as_i32);
                let gain=match a.last(){Some(JValue::Float(v)) if v.is_finite()=>*v,_=>1.};
                let file=a.iter().find_map(|v|match v{JValue::Str(Some(s))=>s.rsplit('/').next(),_=>None});
                if let Some(f)=file.filter(|_|matches!(n,"playSound"|"loadMusic")) {
                    let now=self.state.clock.get() as u64+self.state.start.get().map_or(0,|t|t.elapsed().as_millis() as u64);
                    self.state.cues.borrow_mut().mark(n,f,now);
                }
                let entry=file.and_then(|f|self.rows.get(&format!("GloftBPHP/data/audio/{f}"))).and_then(|v|v.first());
                let (ptr,len)=match entry{
                    Some(&(_,_,size,pos))=>(unsafe{(&*self.pack)[pos..pos+size].as_ptr()},size as i32),
                    None=>(std::ptr::null(),0),
                };
                #[cfg(windows)]
                if std::env::var_os("RD_TRACE_AUDIO").is_some() && (n.starts_with("play")||n=="loadMusic"){
                    eprintln!("AUDIO {n} {id} {} bytes={len}",file.unwrap_or("-"));
                }
                #[cfg(windows)]
                if self.state.rate_test && (n.starts_with("play") || n=="loadMusic") {
                    eprintln!("STAMP {} {} {n} {id} {}",self.state.clock.get(),self.state.extra.get(),file.unwrap_or("-"));
                }
                let Ok(op)=CString::new(n) else{return JValue::Int(0)};
                JValue::Int(unsafe{rd_audio_cmd(self.audio,op.as_ptr(),id,arg,gain,ptr,len)})
            }
            "GetPlayListName"=>JValue::Bytes(Vec::new()),
            _=>JValue::Void
        }
    }
}
// Prison B04. At 90 Hz the player's horizontal movement can stop at the lip
// while vertical motion continues, then the guest returns to the upper floor.
// Read only the pinned build's current HUD character. Never move it or touch saves.
fn prison_drop(e:&Emu,instance:u32,tail:&mut u8)->bool{
    let read=|addr:u32|e.mem.r32(addr);
    let valid=|p:u32|p&3==0 && e.hle.heap.contains(p);
    let game=read(instance);
    if !valid(game) || read(game+40)!=3124 || !valid(read(game+0x30)){
        *tail=0;return false
    }
    let hud=read(game+0x18);
    if !valid(hud){*tail=0;return false}
    let player=read(hud+0x4c);
    if !valid(player) || !valid(player+0xa8){*tail=0;return false}
    let pos=|offset:u32|f32::from_bits(read(player+offset));
    let (x,y,z)=(pos(0xa0),pos(0xa4),pos(0xa8));
    if (-10520.0..=-10120.0).contains(&x) && (330.0..=570.0).contains(&y)
        && (z+3112.0).abs()<=155.0 {
        *tail=15; // finish the descent and settle before returning to 90 Hz
        true
    }else if *tail>0{*tail-=1;true}else{false}
}
fn run(lib:&[u8],pack:&[u8],ctx:*mut c_void,frames:u32)->Result<String,String>{
    let mut rows:HashMap<String,Vec<_>>=HashMap::new();
    let mut total=0;
    for line in include_str!("../ranges.tsv").lines(){
        let mut fields=line.split('\t');
        let path=fields.next().unwrap().to_owned();
        let v:Vec<usize>=fields.map(|v|v.parse().unwrap()).collect();
        if v[3]!=total || v[1]+v[2]>v[0]{return Err("invalid plan".into())}
        total+=v[2];
        rows.entry(path).or_default().push((v[0],v[1],v[2],v[3]));
    }
    if total!=pack.len(){return Err("pack size".into())}
    let state=Rc::new(Status{
        #[cfg(windows)] rate_test:std::env::var_os("RD_RATE_TEST").is_some(),
        ..Default::default()
    });
    #[cfg(windows)]
    state.fixed.set(state.rate_test);
    let path=unsafe{preview_profile(ctx)};
    let root=if path.is_null(){None}else{Some(unsafe{CStr::from_ptr(path)}.to_str().map_err(|_|"save path")?.into())};
    let saves=Rc::new(RefCell::new(Profile::open(root).map_err(|e|format!("open save: {e}"))?));
    let audio=if frames==0{unsafe{rd_audio_new()}}else{std::ptr::null_mut()};
    let host=Screen{ctx,pack,state:state.clone(),rows,saves:saves.clone(),audio};
    #[cfg(not(rd_divide_probe))]
    let mut e=Emu::new(lib,Box::new(host))?;
    #[cfg(not(rd_divide_probe))]
    let mut core=Engine::attach(&mut e)?;
    #[cfg(rd_divide_probe)]
    let (mut e,mut core)={
        let mut guest=Emu::new_with_divide(lib,Box::new(host),true)?;
        crate::divide::install(&mut guest.mem);
        let engine=Engine::attach_from(&mut guest,crate::divide::BASE)?;
        for (name,signed) in [("__aeabi_idiv",true),("__aeabi_uidiv",false)]{
            engine.check_quotient(crate::divide::resolve(name).unwrap(),signed)?;
        }
        (guest,engine)
    };
    core.preview=true;
    e.native=Some(core);
    e.run_init_array()?;
    let env=e.hle.jni.env;
    let cls=e.hle.jni.new_obj(hle::jni::JObj::Class("Game".into()));
    let a=["CN","GL_00","samsung_GT-I9000","2.3.3","1.0.5"].map(|v|e.hle.jni.new_string(v));
    let mut call=|name:&str,args:&[u32]|{
        let result=e.call_export(&format!("Java_com_gameloft_android_GAND_GloftBPHP_ML_{name}"),args);
        if let Some(err)=state.miss.borrow_mut().take(){return Err(err)}
        result.map_err(|s|format!("{name}: {s}"))
    };
    call("Game_nativeGetInfo",&[env,cls,a[0],a[1],a[2],a[3]])?;
    let (mut gw,mut gh)=(0,0);
    unsafe{preview_size(ctx,&mut gw,&mut gh)};
    call("GameRenderer_nativeInit",&[env,cls,2,gw,gh,a[4]])?;
    call("GLMediaPlayer_nativeInit",&[env,cls,0])?;
    call("GLMediaPlayer_nativeGetTotalSounds",&[env,cls])?;
    call("GLMediaPlayer_nativeGetTotalMusics",&[env,cls])?;
    call("Game_nativeInit",&[env,cls])?;
    call("GameRenderer_nativeResize",&[env,cls,gw,gh])?;
    let render=*e.lib.exports.get("Java_com_gameloft_android_GAND_GloftBPHP_ML_GameRenderer_nativeRender").ok_or("render missing")?;
    let touch=*e.lib.exports.get("Java_com_gameloft_android_GAND_GloftBPHP_ML_GameGLSurfaceView_nativeOnTouch").ok_or("touch missing")?;
    let mut frame=0u32;
    let gameplay=e.lib.exports.get("_ZN8Gameplay10s_instanceE").copied();
    let mut drop_tail=0;
    let mut touches=0;
    let mut prior=0.;
    let mut writes=0;
    let status=||{
        let mut b=[0 as c_char;160];
        unsafe{rd_audio_stats(audio,b.as_mut_ptr(),b.len() as i32)};
        let msg=unsafe{CStr::from_ptr(b.as_ptr())}.to_string_lossy();
        let p=saves.borrow();
        format!("save={} reads={} writes={} recovered={} {msg}{}",p.restored,p.loads,p.writes,p.recovered,state.cues.borrow().summary())
    };
    'session: while frames==0 || frame<frames {
        if frames==0 {
            let mut clock=0;
            let mut packet=0u64;
            let guard=gameplay.is_some_and(|g|prison_drop(&e,g,&mut drop_tail));
            // Retry input at the same frame. Do not advance the drop guard,
            // guest clock, touch queue or audio cursors while backgrounded.
            loop {
                match unsafe {preview_next(ctx,frame,&mut clock,&mut packet,guard as u32)} {
                    0=>break 'session,
                    1=>break,
                    4=>{state.fixed.set(true);break},
                    2=>{
                        if state.start.get().is_none(){state.start.set(Some(Instant::now()))}
                        break
                    },
                    3=>{
                        let paused=Instant::now();
                        unsafe{rd_audio_suspend(audio,1)};
                        match unsafe{preview_resume(ctx)} {
                            0=>break 'session,
                            1=>{},
                            _=>return Err("resume callback".into())
                        }
                        unsafe{rd_audio_suspend(audio,0)};
                        if let Some(origin)=state.start.get(){
                            state.start.set(Some(origin+paused.elapsed()));
                        }
                    },
                    _=>return Err("input callback".into())
                }
            }
            e.native.as_mut().unwrap().begin_frame(e.icount);
            #[cfg(windows)]
            if state.rate_test {
                if state.clock.get()>=25000 && state.extra.get()>0 {
                    eprintln!("POLL {} {}",state.clock.get(),state.extra.get());
                }

                if packet!=0 {eprintln!("INPUT {clock} {packet:x}");}
            }
            if state.fixed.get() {
                state.extra.set((state.clock.get()+state.extra.get()).saturating_sub(clock));
                state.polls.set(0);
            }
            state.clock.set(clock);
            // Both fingers are delivered before the same render, with stable guest IDs.
            for slot in 0..2u32 {
                let event=(packet>>(32*slot)) as u32;
                if event==0 {continue}
                if event>>20==0 {return Err("invalid touch".into())}
                let (action,x,y)=((event>>20)-1,(event>>10)&1023,event&1023);
                if action>2 || x>=800 || y>=480 {return Err("invalid touch".into())}
                // Preserve the fixed 10-bit transport and map endpoints exactly.
                let gx=(x*(gw-1)+399)/799;
                let gy=(y*(gh-1)+239)/479;
                e.call(touch,&[env,cls,action,gx,gy,slot]).map_err(|s|format!("touch {frame}/{slot}: {s}"))?;
                touches+=1;
            }
        }else{
            state.clock.set((frame+1)*33);
        }
        frame+=1;
        let res=e.call(render,&[env,cls]);
        if let Some(err)=state.miss.borrow_mut().take(){return Err(err)}
        res.map_err(|s|format!("render {frame}: {s}"))?;
        hle::thread::run_background(&mut e,2_000_000)?;
        saves.borrow_mut().flush().map_err(|e|format!("save commit: {e}"))?;
        if frames==0 {
            let now=state.clock.get() as f64+state.start.get().map_or(0.,|t|t.elapsed().as_secs_f64()*1000.);
            let now=now+state.extra.get() as f64;
            unsafe{rd_audio_tick(audio,((now-prior).clamp(0.,100.)*48.) as u32)};
            prior=now;
            if frame%60==1 || saves.borrow().writes!=writes {
                writes=saves.borrow().writes;
                let s=CString::new(status()).unwrap();
                unsafe{preview_status(ctx,s.as_ptr())};
            }
        }
        if let Some(err)=state.miss.borrow_mut().take(){return Err(err)}
        if unsafe{preview_finish(ctx,frame)}!=0{return Err(format!("GL frame {frame}"))}
    }
    #[cfg(windows)]
    if std::env::var_os("RD_TRACE_AUDIO").is_some(){eprintln!("SESSION {}",status());}
    Ok(format!("frames={frame} calls={} read={} ticks={} touches={touches}",e.hle.gl.calls,state.read.get(),e.icount))
}
#[no_mangle]
pub unsafe extern "C" fn rd_preview(lib:*const u8,n:usize,pack:*const u8,len:usize,ctx:*mut c_void,frames:u32,out:*mut u8,cap:usize)->i32{
    if lib.is_null()||n!=7931887||pack.is_null()||ctx.is_null()||frames>240||out.is_null()||cap<2{return -1}
    let (rc,s)=match run(std::slice::from_raw_parts(lib,n),std::slice::from_raw_parts(pack,len),ctx,frames){
        Ok(s)=>(0,s),Err(s)=>(1,s)
    };
    let k=s.len().min(cap-1);
    std::ptr::copy_nonoverlapping(s.as_ptr(),out,k);
    *out.add(k)=0;
    rc
}
