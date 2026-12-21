// Part of RoundHud. Append to the recognized HUD batch, using an opaque
// white sample from its atlas. Coordinates share the guest's input grid.
void slider(const E& edit,int w,int h,float z){
    using Color=uint32_t;
    constexpr Color white=0xfff4f5f6, gold=0xff53c6ff, ink=0xe5201c19;
    float sx=(w-1)/799.f,sy=(h-1)/479.f,aspect=sy/sx;
    auto vertex=[&](float x,float y,Color c){
        batch.push_back({x*sx,y*sy,z,1237.5f/2048,57.5f/2048,c});
    };
    auto rect=[&](float x,float y,float r,float b,Color c){
        vertex(x,y,c);vertex(x,b,c);vertex(r,b,c);
        vertex(x,y,c);vertex(r,b,c);vertex(r,y,c);
    };
    auto disc=[&](float x,float y,float r,Color c){
        auto& a=unit();
        for(int i=0;i<40;i++){
            vertex(x,y,c);
            for(int j:{i+1,i})vertex(x+a[j][0]*r*aspect,y+a[j][1]*r,c);
        }
    };
    auto& t=edit.pending[edit.selected];
    if(t.rx<=0)return;
    for(float i:{-1.f,1.f})for(float j:{-1.f,1.f}){
        float x=std::clamp(t.x+i*(t.rx+4),3.f,796.f),y=std::clamp(t.y+j*(t.ry+4),3.f,476.f);
        rect(x-(i>0?10:1),y-1.5f,x+(i>0?1:10),y+1.5f,gold);
        rect(x-1,y-(j>0?12:1),x+1,y+(j>0?1:12),gold);
    }
    int n=edit.sizes[edit.selected];
    float y=edit.barY,x=E::left+(n-80)*2.f;
    rect(235,y-28,609,y+28,ink);
    rect(235,y-28,609,y-27,0x68ffffff);
    rect(235,y+27,609,y+28,0x48000000);
    rect(E::left,y-2,E::right,y+2,0xff716d68);
    rect(E::left,y-2,x,y+2,gold);
    for(int i=0;i<=24;i+=3){
        float tick=E::left+i*10;
        rect(tick-0.7f,y+6,tick+0.7f,y+10,0x80ffffff);
    }
    disc(x,y,13,ink);disc(x,y,10,gold);disc(x,y,5,white);
    for(float mark:{254.f,551.f})rect(mark-7,y-1.5f,mark+7,y+1.5f,white);
    rect(550,y-9,552,y+9,white);
    // Percentage with compact seven-segment digits.
    auto digit=[&](int value,float x){
        constexpr int masks[]={63,6,91,79,102,109,125,7,127,111};
        int m=masks[value];
        if(m&1)rect(x,y-10,x+8,y-8,white);
        if(m&2)rect(x+6.3f,y-9,x+8,y,white);
        if(m&4)rect(x+6.3f,y,x+8,y+9,white);
        if(m&8)rect(x,y+8,x+8,y+10,white);
        if(m&16)rect(x,y,x+1.7f,y+9,white);
        if(m&32)rect(x,y-9,x+1.7f,y,white);
        if(m&64)rect(x,y-1,x+8,y+1,white);
    };
    if(n>=100)digit(n/100,565);
    digit((n/10)%10,575);digit(n%10,585);
    disc(596,y-5,2,white);disc(602,y+6,2,white);
    for(int i=-7;i<=7;i++)rect(598-i*.42f,y+i,600-i*.42f,y+i+1,white);
}
