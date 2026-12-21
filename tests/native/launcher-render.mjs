// Local, headless layout smoke for the packaged offline launcher, with a stub Android bridge.
import {createServer} from 'node:http';
import {readFileSync,mkdtempSync,existsSync} from 'node:fs';
import {spawn} from 'node:child_process';
import {once} from 'node:events';
import path from 'node:path';
import assert from 'node:assert/strict';
const folder=path.resolve(process.argv[2],'assets');
const browser='C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const work=mkdtempSync(path.resolve('out/launcher-smoke-'));
const source=readFileSync(path.join(folder,'index.html'),'utf8');
const mock='<script>window.RetroPreview={hud:()=>true,textureStatus:()=>"M16 4× · 手臂 2×"};window.caches.match=async()=>({ok:true});</script>';
const server=createServer((req,res)=>{
  const file=req.url.slice(1);
  if(file==='index.html'){
    res.setHeader('Content-Type','text/html;charset=utf-8');
    res.end(source.replace('<script type="module"',mock+'<script type="module"'));return;
  }
  if(/^[a-z-]+\.js$/.test(file) && existsSync(path.join(folder,file))){
    res.setHeader('Content-Type','text/javascript');
    res.end(readFileSync(path.join(folder,file)));return;
  }
  res.writeHead(404).end();
});
server.listen(0,'127.0.0.1');await once(server,'listening');
try{
  for(const size of ['812,373','640,320']){
    const png=path.join(work,size+'.png');
    const args=['--headless=new','--disable-extensions','--no-first-run','--disable-background-networking',
      '--no-default-browser-check','--force-device-scale-factor=1','--user-data-dir='+path.join(work,'edge-'+size),
      '--screenshot='+png,'--window-size='+size,'--virtual-time-budget=1600','--dump-dom',
      'http://127.0.0.1:'+server.address().port+'/index.html'];
    const child=spawn(browser,args,{windowsHide:true,stdio:['ignore','pipe','ignore'],timeout:30000});
    const chunks=[];child.stdout.on('data',d=>chunks.push(d));
    const [rc]=await once(child,'exit');
    assert.equal(rc,0);
    const page=Buffer.concat(chunks).toString();
    assert(page.includes('本地资源已就绪') && page.includes('材质包 · M16 4× · 手臂 2×'));
    assert(page.includes('<button id="rd-menu">启动游戏</button>'));
    assert(existsSync(png));
    console.log('PASS launcher render',png);
  }
}finally{server.close();}
