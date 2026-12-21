// Same three test positions as transition.rs, with the 60 Hz intro.
// Do not generate contacts here. All gestures pass through the real renderer.
pub fn hud_corridor(e: &mut Emu, frame: u32) -> Result<(),String> {
    let target = match frame {
        3300 => "TriggerCheckPoint_C03",
        3380 => "TriggerZoneOnce_PrsLastStandDialogueC01",
        3540 => "WayPoint_PrsLastStandMcWarpC01",
        _ => return Ok(()),
    };
    let game = e.mem.r32(e.lib.exports["_ZN8Gameplay10s_instanceE"]);
    if game == 0 || e.mem.r32(game+40) != 3124 { return Err("expected prison".into()) }
    let world = e.mem.r32(game+0x30);
    let hud = e.mem.r32(game+0x18);
    if hud == 0 || world == 0 { return Err("prison not ready".into()) }
    let player = e.mem.r32(hud+0x4c);
    if player == 0 { return Err("missing prisoner".into()) }
    warp(e,world,player,target)?;
    eprintln!("HUD_CORRIDOR {frame} {target}");
    Ok(())
}
