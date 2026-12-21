// Supplement the five resident archives from the already imported local cache.
// Do not change the cache format or touch either save database.
export function extraPlan(manifest,enabled) {
  const files=enabled ? Object.entries(manifest).filter(([name])=>!name.toLowerCase().endsWith('.pak')) : [];
  let bytes=0;
  for(const [,size] of files) {
    if(!Number.isSafeInteger(size)||size<0)throw Error('资源大小无效，请检查数据包。');
    bytes+=size;
  }
  if(bytes>192*1024*1024 || files.length>4096)
    throw Error('资源超出预加载上限，请关闭战役预加载后重试。');
  return {files,bytes};
}

export async function loadExtras(plan,resident,url,visible,progress) {
  if(!plan.files.length)return;
  const cache=await caches.open('mc2-local-game-v1');
  let cursor=0,loaded=0,nextProgress=0,failed=false;
  async function load() {
    while(!failed && cursor<plan.files.length) {
      const [key,size]=plan.files[cursor++];
      await visible();
      if(failed)return;
      const response=await cache.match(url(key));
      if(!response?.ok)throw Error('本地资源不完整，请检查导入的数据包。');
      const data=new Uint8Array(await response.arrayBuffer());
      if(data.length!==size)throw Error('本地资源长度不符，请检查导入的数据包。');
      if(failed)return;
      resident.set(key,data);
      loaded+=size;
      if(loaded>=nextProgress || loaded===plan.bytes) {
        progress(loaded);
        nextProgress=loaded+1024*1024;
      }
    }
  }
  try {
    await Promise.all(Array.from({length:Math.min(6,plan.files.length)},load));
  } catch(error) {
    failed=true;
    for(const [key] of plan.files)resident.delete(key);
    throw error;
  }
}
