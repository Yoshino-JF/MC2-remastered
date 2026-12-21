#include "../../native/preview/hud_layout.h"
#include <cassert>
#include <cstdio>

int main(){
    HudLayout l;
    l.enabled=true;l.preset=5;
    auto& e=l.editor;
    auto p=HudEditor::point;
    auto frame=[&](bool menu,bool visible=true){
        e.pending[1]={650,431,35,45,774,458};
        e.menu=menu;l.drawn=visible;l.finish();
    };
    e.load(1);
    assert(e.sizes==HudEditor::defaults);
    frame(false);
    // A second finger in combat must not scale the sight or drop a release.
    uint64_t second=uint64_t(p(2,111,321))<<32;
    assert(l.input(p(2,675,430)|second)==(p(2,774,458)|second));
    assert(l.input(p(1,675,430)|(uint64_t(p(1,111,321))<<32))==(p(1,774,458)|(uint64_t(p(1,111,321))<<32)));
    assert(e.sizes==HudEditor::defaults);
    frame(true);
    assert(l.input(p(2,650,431))==p(2,774,458));
    assert(l.input(p(1,650,431))==p(1,774,458));
    assert(!l.input(p(2,376,112)));
    assert(!l.input(p(3,72,277)) && e.sizes[1]==80);
    assert(!l.input(p(3,749,420)) && e.sizes[1]==200);
    assert(!l.input(p(1,749,420)));
    assert(!l.input(p(2,254,112)) && e.sizes[1]==195);
    assert(!l.input(p(1,254,112)));
    assert(!l.input(p(2,551,112)) && e.sizes[1]==200);
    assert(!l.input(p(1,551,112)));
    l.input(p(2,420,277));frame(false);
    assert(e.editing && !e.changed);
    l.input(p(1,420,277));frame(false,false);
    assert(e.changed && (e.packed()&65535)==51325);
    auto accepted=e.packed();
    HudEditor cold;
    cold.load(accepted);
    assert(cold.sizes==e.sizes);
    cold.load(51325);
    assert(cold.packed()==accepted);
    e.changed=false;
    frame(true);l.input(p(2,423,196));frame(false);
    l.input(p(1,423,196));frame(true);
    assert(e.sizes==HudEditor::defaults);
    frame(false,false);
    assert(!e.changed && e.packed()==accepted);
    frame(true);
    assert(l.input(p(2,650,431))==p(2,774,458));
    assert(l.input(p(3,580,340))==p(3,580,340));
    assert(l.input(p(1,580,340))==p(1,580,340));
    l.reset();
    assert(!e.editing && l.input(p(2,650,431))==p(2,650,431));
    for(int k=0;k<HudEditor::count;k++){
        l.reset();
        e.pending[k]={110,275,40,38,119,274};
        e.menu=l.drawn=true;l.finish();
        l.input(p(2,110,275));l.input(p(1,110,275));
        assert(e.selected==k);
        auto expected=e.sizes;
        expected[k]=145;
        assert(!l.input(uint64_t(p(2,416,112))<<32));
        assert(!l.input(uint64_t(p(1,416,112))<<32));
        assert(expected==e.sizes);
    }
    std::puts("PASS seven editor targets, slider capture, combat slot ownership, accept, reset and discard");
}
