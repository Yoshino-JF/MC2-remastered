// Desktop-only regression fixture. Move to the approach once, then feed joystick
// input and observe the guest's own collision response. No edits during the jump.
#[derive(Default)]
pub struct DropReplay {
    time: u32,  // 1/180 s units so both 60 and 90 Hz steps are exact
    protected: u32,
    airborne: bool,
    low: bool,
    released: bool,
    walked: Option<u32>,
}
impl DropReplay {
    pub fn step(&mut self, e: &mut Emu, f: u32, packet: &mut u64,
                clock: &mut u32, guard: bool) -> Result<(),String> {
        if f < 2510 { return Ok(()) }
        *packet=0;
        if f==2720 || f==2726 {
            *packet=((if f==2720 {2} else {1})<<20)|(33<<10)|452;
        }
        if f < 3280 { return Ok(()) }
        let game=e.mem.r32(e.lib.exports["_ZN8Gameplay10s_instanceE"]);
        let world=e.mem.r32(game+0x30);
        let player=e.mem.r32(e.mem.r32(game+0x18)+0x4c);
        if world==0 || player==0 || e.mem.r32(game+40)!=3124 {return Err("not in prison".into())}
        let mode=std::env::var("RD_DROP_MODE").unwrap();
        let k=f-3280;
        if k==0 {
            if guard {return Err("guard active at spawn".into())}
            warp(e,world,player,"InteractionZoneJumpDown_PrsPilotB04")?;
        }
        let coord=|n:u32|f32::from_bits(e.mem.r32(player+0xa0+n));
        let (x,y,z)=(coord(0),coord(4),coord(8));
        if k==12 {
            let offset=std::env::var("RD_DROP_DX").ok().and_then(|s|s.parse::<f32>().ok()).unwrap_or(165.);
            let v=e.hle.scratch+3100;
            for (i,n) in [x+offset,y,z].into_iter().enumerate() {e.mem.w32(v+4*i as u32,n.to_bits());}
            e.call_export("_ZN10GameObject11SetPositionERKN6glitch4core8vector3dIfEE",&[player,v])?;
        }
        *clock=54666+self.time*1000/180;
        if self.time>=90 {
            let first=*self.walked.get_or_insert(k);
            if k==first {*packet=(2<<20)|(140<<10)|340;}
            if k==first+2 {*packet=(3<<20)|(140<<10)|215;}
            let jumping=e.mem.r8(player+0x6c0)!=0;
            self.airborne|=jumping;
            self.low|=jumping && y<430.;
            if k%3==0 {eprintln!("DROP t={} x={x:.2} y={y:.2} z={z:.2} jump={jumping} guard={guard}",self.time);}
        }
        // Like LiveMenu, choose the interval for the *next* submission.
        let protect=mode=="auto" && guard;
        if protect {self.protected+=1;}
        if self.protected>0 && !protect && self.low {self.released=true;}
        self.time+=if mode=="60" || protect {3} else {2};
        if k==224 {
            let landed=x < -10470. && y<300. && e.mem.r8(player+0x6c0)==0;
            let bounced=(x+10302.).abs()<10. && (y-480.).abs()<8.;
            if !self.airborne || !self.low || (if mode=="90" { !bounced } else { !landed })
                || (mode=="auto" && (!self.released || guard)){
                return Err(format!("drop {mode} x={x} y={y} landed={landed} bounced={bounced} protected={}",self.protected))
            }
            eprintln!("DROP OK {mode} landed={landed} bounced={bounced} protected={} released={}",self.protected,self.released);
        }
        Ok(())
    }
}
