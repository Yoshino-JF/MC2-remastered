// Read-only desktop diagnostics for the pinned campaign build. No calls into the game.
use crate::Emu;

pub fn sample(e:&Emu,frame:u32,instance:u32){
    if frame<2510 || frame%10!=0 { return }
    let r=|a|e.mem.r32(a);
    let valid=|p:u32|p&3==0 && e.hle.heap.contains(p) && e.hle.heap.contains(p+0xa8);
    let game=r(instance);
    // The elevator to floor four loads a second oil-rig scene.
    if !valid(game) || !matches!(r(game+40), 2845 | 2926) { return }
    if frame==2510 { eprintln!("OIL_SCENE {}",r(game+40)); }
    let world=r(game+0x30);
    let hud=r(game+0x18);
    if !valid(world) || !valid(hud) { return }
    let player=r(hud+0x4c);
    if !valid(player) {return}
    let pos=|o:u32|[0xa0u32,0xa4,0xa8].map(|n|f32::from_bits(r(o+n)));
    let [x,y,z]=pos(player);
    eprintln!("OIL {frame} {x:.1} {y:.1} {z:.1}");
    if frame!=2510 {return}
    let list=r(world+8);
    if !valid(list){return}
    let mut obj=r(list+4);
    let mut seen=std::collections::HashSet::new();
    while valid(obj) && seen.len()<5000 && seen.insert(obj){
        let name=r(obj+8);
        if (crate::mem::LIB_BASE..crate::mem::HEAP_END-96).contains(&name){
            let bytes=e.mem.slice(name,96);
            if let Some(n)=bytes.iter().position(|b|*b==0){
                let data=&bytes[..n];
                if data.iter().all(|b|b.is_ascii_graphic()){
                    let text=String::from_utf8_lossy(data);
                    let lower=text.to_ascii_lowercase();
                    if ["elev","lift","button","interact","checkpoint","switch","generator","activat","panel"].iter().any(|k|lower.contains(k)){
                        let [a,b,c]=pos(obj);
                        eprintln!("LANDMARK {text} {a:.1} {b:.1} {c:.1}");
                    }
                }
            }
        }
        obj=r(obj+0x40);
    }
}
