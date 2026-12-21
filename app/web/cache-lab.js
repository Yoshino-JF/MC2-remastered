// Read the launcher's original cache without fetching, importing or updating game files.
export async function checkCachedLibrary(bridge,storage,base){
  let ready=false;
  try{
    const response=await storage.match(new URL('libsandstorm2.so',base).href,
      {cacheName:'mc2-local-game-v1'});
    if(response?.ok){
      const blob=await response.blob();
      if(blob.size===7931887){
        const bytes=new Uint8Array(await blob.arrayBuffer());
        for(let offset=0;offset<bytes.length;offset+=24576){
          const part=bytes.subarray(offset,offset+24576);
          if(!bridge.part(offset,btoa(String.fromCharCode(...part))))return;
        }
        ready=true;
      }
    }
  }catch{ /* Missing storage still permits the self-test. */ }
  finally{bridge.open(ready);}
}
export function setupLab(){
  const button=document.getElementById('rd-lab');
  if(!button || !window.RetroLab)return;
  button.hidden=false;
  button.onclick=async()=>{
    const start=document.getElementById('start');
    if(button.disabled)return;
    const disabled=start.disabled;
    button.disabled=start.disabled=true;
    const text=button.textContent;
    button.textContent='读取缓存…';
    try{await checkCachedLibrary(window.RetroLab,window.caches,new URL('game/',location.href));}
    finally{button.disabled=false;start.disabled=disabled;button.textContent=text;}
  };
}
