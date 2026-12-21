"""MC2 pilot • Python 3.10+. All paths relative to the extracted kit."""
import argparse, hashlib, io, json, struct, time, zipfile, zlib
from pathlib import Path

HOME=Path(__file__).resolve().parent
TASKS={r['id']:r for r in json.loads((HOME/'tasks.json').read_text(encoding='utf-8'))}
def require(cond,msg):
    if not cond: raise ValueError(msg)
def digest(b):return hashlib.sha256(b).hexdigest()

def source(path,task):
    group,inner=task['path'].split('/',1)
    with zipfile.ZipFile(path) as z:
        outer=z.getinfo('GloftBPHP/data/'+group+'.pak')
        require(outer.file_size<200_000_000,'资源包版本或尺寸不匹配')
        with zipfile.ZipFile(io.BytesIO(z.read(outer))) as p:
            entry=p.getinfo(inner)
            require(entry.file_size<12_000_000,'原始记录过大')
            b=p.read(entry)
    require(digest(b)==task['sha256'],'资源 SHA-256 不符，请核对 1.0.5 版本与任务号')
    return b

def preview(path,task):
    b=source(path,task)
    import texture2ddecoder as decoder
    import tkinter as tk
    n=task['side']
    bits=struct.unpack_from('<I',b,24)[0]
    data=decoder.decode_pvrtc(b[52:52+n*n*bits//8],n,n,bits==2)
    rgb=bytearray(n*n*3)
    for i in range(3):rgb[i::3]=data[2-i::4]
    win=tk.Tk();win.title(task['id']+' | RGB / Alpha')
    def ppm(buf):return tk.PhotoImage(data=f'P6\n{n} {n}\n255\n'.encode()+buf,format='PPM')
    img=ppm(rgb);label=tk.Label(win,image=img);label.pack()
    if task['alpha']:
        for i in range(3):rgb[i::3]=data[3::4]
        alpha=ppm(rgb)
        tk.Button(win,text='RGB',command=lambda:label.configure(image=img)).pack(side='left')
        tk.Button(win,text='Alpha',command=lambda:label.configure(image=alpha)).pack(side='left')
    win.mainloop()

def png(data,t):
    require(data.startswith(b'\x89PNG\r\n\x1a\n'),'需要 PNG')
    cur=8;compressed=bytearray();n=t['side'];end=False;c=0
    while cur+12<=len(data):
        size,kind=struct.unpack_from('>I4s',data,cur);cur+=8
        require(cur+size+4<=len(data),'PNG 分块截断')
        b=data[cur:cur+size];cur+=size
        require(zlib.crc32(kind+b)==struct.unpack_from('>I',data,cur)[0],'PNG CRC 错误')
        cur+=4
        if kind==b'IHDR':
            require(cur==33 and size==13,'PNG header')
            w,h,depth,typ,codec,filtering,interlace=struct.unpack('>IIBBBBB',b)
            require(w==h==n,f'必须为 {n} × {n}，当前 {w} × {h}')
            require(depth==8 and typ in (2,6) and codec==filtering==interlace==0,'只收非交错 RGB8 / RGBA8')
            c=3 if typ==2 else 4
        elif kind==b'IDAT':compressed.extend(b)
        elif kind==b'IEND':
            require(not size,'IEND');end=True;break
        else:
            require(c and kind[0]&32 and kind not in (b'acTL',b'fcTL',b'fdAT',b'tRNS',b'eXIf',b'iTXt',b'zTXt',b'tEXt'),'不收动画、隐藏透明度、文字或 EXIF，请导出干净 PNG')
    require(end and cur==len(data) and c and compressed,'PNG 结构不完整')
    limit=n*(1+n*c);z=zlib.decompressobj();raw=z.decompress(compressed,limit+1)
    require(len(raw)==limit and z.eof and not z.unused_data,'像素流不匹配')
    if t['alpha'] and c==3:
        require(t['id']=='B04','此项须保留透明通道')
        print('B04 RGB 色层，需主线合回原始 Alpha 后复测')
    prev=bytearray(n*c);a=hashlib.sha256();totals=[0,0,0]
    for j in range(n):
        start=j*(n*c+1);f=raw[start];require(f<=4,'PNG 滤波类型')
        row=bytearray(raw[start+1:start+1+n*c])
        if f:
            for i in range(n*c):
                left=row[i-c] if i>=c else 0
                up=prev[i]
                if f==1:v=left
                elif f==2:v=up
                elif f==3:v=(left+up)//2
                else:
                    corner=prev[i-c] if i>=c else 0
                    p=left+up-corner
                    dl,du,dc=abs(p-left),abs(p-up),abs(p-corner)
                    v=left if dl<=du and dl<=dc else up if du<=dc else corner
                row[i]=(row[i]+v)&255
        if c==4:
            if not t['alpha']:require(min(row[3::4])==255,'此项应为不透明图')
            a.update(row[3::4])
        for k in range(3):totals[k]+=sum(row[k::c])
        prev=row
    if t['alpha'] and c==4:require(a.hexdigest()==t['alpha_sha256'],'透明度与基准不一致，不可交付')
    return [round(v/(n*n),1) for v in totals]

def output(key):
    task=TASKS[key]
    require(task['owner']=='B','任务不属于协作者 B')
    folder=HOME/'return'
    require(folder.is_dir() and not folder.is_symlink(),'请使用 return 目录')
    payload={}
    for ext,limit in [('png',12*1024**2),('json',16384)]:
        p=folder/(key+'.'+ext)
        require(not p.is_symlink() and p.is_file() and p.stat().st_size<=limit,'缺失或大小异常 '+p.name)
        payload[p.name]=p.read_bytes()
    pixels=payload[key+'.png'];mean=png(pixels,task)
    ticket=json.loads(payload[key+'.json'].decode('utf-8-sig'))
    require(ticket['id']==key and ticket['base']==task['sha256'],'任务号或源指纹不匹配')
    for k in ('active_s','wait_s','machine_s','attempts'):
        x=ticket[k];require(type(x)==int and 0<=x<1000000,'工时和轮数必须为非负整数')
    require(ticket['active_s']>0 and ticket['attempts']>0,'请记录实际人工秒数与轮数')
    for k in ('reference','method','review','risk'):
        require(isinstance(ticket[k],str) and ticket[k].strip(),'请填写 '+k)
    print(key,'PASS 规格检查',mean,'基准',task['mean'][:3],'仍需人工验收')
    return payload

def main():
    cli=argparse.ArgumentParser()
    cli.add_argument('op',choices=['verify','list','match','view','check','pack'])
    cli.add_argument('ids',nargs='*')
    cli.add_argument('--game',type=Path)
    opt=cli.parse_args();start=time.perf_counter()
    require(all(k in TASKS for k in opt.ids),'任务号无效')
    if opt.op=='verify':
        for line in (HOME/'SHA256SUMS.txt').read_text().splitlines():
            value,name=line.split('  ',1);p=(HOME/name).resolve()
            require(p.is_relative_to(HOME) and digest(p.read_bytes())==value,'校验失败 '+name)
        print('PASS 发包文件完整')
    elif opt.op=='list':
        for r in TASKS.values():
            print(r['owner'],r['id'],r['title'],r['side'],r['minutes'])
    elif opt.op in ('view','match'):
        require(opt.game and opt.game.is_file(),'--game 请填本机 1.0.5 资源 ZIP 路径')
        if opt.op=='view':
            require(len(opt.ids)==1,'每次查看一项')
            preview(opt.game,TASKS[opt.ids[0]])
        else:
            for key in opt.ids or [k for k,t in TASKS.items() if t['owner']=='B']:
                source(opt.game,TASKS[key]);print(key,'PASS SHA-256')
    else:
        require(opt.ids and len(opt.ids)==len(set(opt.ids)),'请指定不重复的任务号')
        files={}
        for key in opt.ids:files.update(output(key))
        if opt.op=='pack':
            name=HOME/('MC2-return-'+'-'.join(sorted(opt.ids))+'-'+time.strftime('%Y%m%d-%H%M%S')+'.zip')
            with zipfile.ZipFile(name,'x',zipfile.ZIP_DEFLATED) as z:
                for file,b in files.items():z.writestr(file,b)
            print(name.name)
    print('elapsed_s',round(time.perf_counter()-start,3))

if __name__=='__main__':
    try:main()
    except (KeyError,ValueError,OSError,ImportError,zipfile.BadZipFile,zlib.error,struct.error,TypeError) as e:
        raise SystemExit('FAIL '+str(e))
