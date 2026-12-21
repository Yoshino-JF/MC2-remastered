// Windows replay only. Layout checked against the guest hash in transition.ps1.
// Jump to the last checkpoint area, then let the original scripts finish the level.
use crate::Emu;

fn warp(e: &mut Emu, world: u32, player: u32, target: &str) -> Result<(), String> {
    let mut obj = e.mem.r32(e.mem.r32(world + 8) + 4);
    for _ in 0..5000 {
        if !e.hle.heap.contains(obj) { break; }
        let name = e.mem.r32(obj + 8);
        if (0x100000..0x1c000000).contains(&name) {
            let bytes = e.mem.slice(name, target.len() + 1);
            if bytes.strip_suffix(&[0]) == Some(target.as_bytes()) {
                e.call_export("_ZN9Character12WarpToObjectEP10GameObjecti", &[player, obj, 0])?;
                return Ok(());
            }
        }
        obj = e.mem.r32(obj + 0x40);
    }
    Err(format!("missing checkpoint object {target}"))
}

#[derive(Default)]
pub struct Transition {
    phase: usize,
    last: Option<(u32, u32, u32)>,
    corridor: Option<u32>,
}
impl Transition {
    pub fn step(&mut self, e: &mut Emu, f: u32, packet: &mut u64, skip: bool) -> Result<(), String> {
        if f < 1450 { return Ok(()); }
        *packet = 0; // replace the two-finger smoke test after the shared menu replay
        let game = e.mem.r32(e.lib.exports["_ZN8Gameplay10s_instanceE"]);
        if game == 0 { return Err(format!("no gameplay at frame {f}")); }
        let level = e.mem.r32(game + 40);
        let world = e.mem.r32(game + 0x30);
        let cine = if world == 0 { 0 } else { e.mem.r32(world + 0x2c0) };
        if self.last != Some((level, world, cine)) {
            eprintln!("frame={f} stage={level} world={world:x} cine={cine} heap_MiB={}", e.hle.heap.live_bytes >> 20);
            self.last = Some((level, world, cine));
        }
        // Do not infer success from the process exiting or the stage ID changing.
        let scene = (level, world != 0, cine);
        let expected = [
            (3124, true, 5), (3124, true, 0), (2845, false, 0),
            (2845, true, 0), (2845, true, 8), (2845, true, 0),
        ];
        if expected.get(self.phase) == Some(&scene) {
            // Reject an ignored skip tap even if both movies eventually end.
            if (self.phase == 1 && (f < 2100) != skip) ||
               (self.phase == 5 && (f < 6100) != skip) {
                return Err(format!("unexpected movie end at {f}, skip={skip}"));
            }
            self.phase += 1;
        }
        if self.phase == 2 {
            // At normal replay speed an idle player can die before the finale.
            // Crouch behind the crates and fire down the corridor.
            let elapsed = f - *self.corridor.get_or_insert(f);
            if elapsed == 53 || elapsed == 59 {
                *packet = ((if elapsed == 53 { 2 } else { 1 }) << 20) | (35 << 10) | 452;
            } else if (70..1080).contains(&elapsed) {
                let action = match elapsed % 16 { 0 => 2, 5 => 1, _ => 0 };
                if action != 0 { *packet = (action << 20) | (734 << 10) | 395; }
            }
        }
        let target = match f {
            1450 => Some("TriggerCheckPoint_C03"),
            1490 => Some("TriggerZoneOnce_PrsLastStandDialogueC01"),
            1570 => Some("WayPoint_PrsLastStandMcWarpC01"),
            _ => None,
        };
        if let Some(target) = target {
            let hud = e.mem.r32(game + 0x18);
            if hud == 0 || level != 3124 || world == 0 { return Err("prison not ready".into()); }
            let player = e.mem.r32(hud + 0x4c);
            if player == 0 { return Err("missing prisoner".into()); }
            warp(e, world, player, target)?;
        }
        for (start, x, y) in [(1800,740,26), (4600,720,430), (5200,718,433), (5500,740,26)] {
            if x == 740 && !skip { continue; }
            if f == start || f == start + 4 {
                *packet = ((if f == start { 2 } else { 1 }) << 20) | (x << 10) | y;
            }
        }
        if f == 7899 {
            if self.phase != expected.len() || scene != (2845, true, 0) {
                // Allow the renderer to write the last frame for diagnosis. The
                // PowerShell runner requires the success marker as well as GLES.
                eprintln!("TRANSITION FAILED step={}/6 scene={scene:?}", self.phase);
                return Ok(());
            }
            eprintln!("TRANSITION OK skip={skip} steps=6");
        }
        Ok(())
    }
}
