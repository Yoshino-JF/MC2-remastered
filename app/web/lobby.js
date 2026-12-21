// Only inspect the game's own 800x480 surface. Never store, transmit or screenshot its contents.
// Reject unknown screens, and give the human seat priority over automation.
export function reader(canvas) {
  const buf=document.createElement('canvas');
  buf.width=400;buf.height=240;
  const ctx=buf.getContext('2d',{willReadFrequently:true});
  return ()=>{
    ctx.drawImage(canvas,0,0,400,240);
    const data=ctx.getImageData(0,0,400,240).data;
    const light=(r,g,b)=>r>163 && g>163 && b>163;
    const dark=(r,g,b)=>r<105 && g<105 && b<105;
    const red=(r,g,b)=>r>125 && r>g*1.6 && r>b*1.6;
    const warm=(r,g,b)=>r>128 && g>45 && b<65 && r>g*1.3;
    const gray=(r,g,b)=>Math.abs(r-b)<12 && Math.abs(r-g)<12;
    const density=(x,y,w,h,fn=light)=>{
      let yes=0,total=0;
      for(let j=y>>1;j<(y+h)>>1;j++)for(let i=x>>1;i<(x+w)>>1;i++){
        const n=(j*400+i)*4; total++;
        if(fn(data[n],data[n+1],data[n+2]))yes++;
      }
      return yes/total;
    };
    const text=(x,y,w)=>density(x,y,w,23)>0.089;
    if(density(48,80,650,32)>0.84 && density(20,160,750,220,gray)>0.85 && text(178,222,50))return 'name';
    if(density(20,121,193,66,warm)>0.5 && text(30,16,111) && text(607,421,93))return 'loadout';
    if(density(5,5,130,31)>0.21 && density(17,302,225,90,red)>0.16 && density(30,43,108,13,dark)>0.40)return 'title';
    if(density(80,88,182,46,red)>0.09 && text(622,173,139) && text(673,294,87) && density(7,414,83,28,dark)>0.45)return 'main';
    if(density(20,112,35,112,warm)>0.42 && text(684,116,82) && text(630,183,135) && !text(635,279,120) && density(442,106,125,39,dark)>0.80 && text(40,422,52))return 'multi';
    if(density(70,256,245,104,dark)>0.80 && text(605,101,159) && text(609,162,155) && text(669,280,100) && density(124,95,74,57,dark)>0.55 && text(40,422,52))return 'wifi';
    if(text(530,425,160) && text(365,425,78) && text(130,422,50) && density(90,420,20,18,dark)>0.85)return 'create';
    if(text(555,23,195) && text(85,53,102) && density(155,120,165,33,dark)>0.67 &&
       density(540,115,45,43)>0.1 && text(365,126,32))return 'found';
    return '';
  };
}
export function automate(canvas,worker,manual,report) {
  const scan=reader(canvas);
  let last='',stable=0,due=0,nameStep=0,named=false,stopped=false,done=false,attempts=0;
  const down=(x,y)=>worker.postMessage({type:'touch',id:0,x,y,action:1});
  const up=(x,y)=>worker.postMessage({type:'touch',id:0,x,y,action:0});
  function tap(x,y,interval=1150) {
    due=performance.now()+interval;
    down(x,y);
    setTimeout(()=>up(x,y),120);
  }
  const actions={
    title:()=>tap(400,230),
    main:()=>tap(679,184),
    multi:()=>tap(672,194),
    wifi:()=>named?tap(688,169):tap(682,294),
    name:()=>{
      const keys=[[518,343],[670,232],[361,232],[705,405]];
      tap(...keys[nameStep],500);
      if(++nameStep===keys.length){nameStep=0;named=true;due=performance.now()+1300;}
    },
    found:()=>{tap(265,135,2500);report('正在加入本地房间');},
    loadout:()=>{tap(650,430,1800);report('陪练已入房，正在准备');}
  };
  const clock=setInterval(()=>{
    if(stopped||document.hidden||manual()||performance.now()<due)return;
    const state=scan();
    if(state!==last){last=state;stable=1;attempts=0;return;}
    if(!Object.hasOwn(actions,state)||++stable<2||attempts>6)return;
    if(done && state!=='loadout')return;
    if(state==='loadout')done=true;
    attempts++;
    actions[state]();
  },320);
  return {stop(){stopped=true;clearInterval(clock);}, live(){done=true;}};
}
