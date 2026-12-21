"""Prepare a non-redistributive workload manifest from the inventory, in memory."""
import io, zipfile, json, hashlib, struct, statistics, sys, time
from pathlib import Path

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
sys.path.insert(0,str(ROOT/'out/texture-pilot-tools'))
import texture2ddecoder
work=[
 ('A01','weapon_atlas_01','武器图集','沿用已有瞄具背板对照，复核共用网格和远处色差。',180,480),
 ('A02','particle_atlas','粒子图集','核对各帧边界、混合方式和黑底亮边。',8,20),
 ('A03','hud_highres','高清 HUD','核对图标像素位置、字形和透明边缘。',15,45),
 ('B01','oilrig1_concretefloor','油井混凝土','已试制。仅作平铺示例，待校色和可见帧。',5,15),
 ('B02','oilrig1_floortilable','油井钢平台','已试制。保留对照，待检验重复纹理和亮度。',5,15),
 ('B03','prison_wall_ext','监狱外墙','先试这一张。灰绿旧墙，保持原有分块和尺度，检查四边连续性。',5,15),
 ('B04','oilrig1_glass','油井玻璃','只改表面细节，逐像素保留原透明度，黑白底检查边缘。',10,30),
 ('B05','oilrig_skybox','油井天空','核对天空布局、地平线和边界；避免新地标、拼缝和色带。',10,35),
 ('B06','prs_marine','监狱陆战队员','先核对服饰参考及 UV 岛。保持五官和装备位置，不增徽记。',25,75),
 ('B07','humvee','车辆','按侧面和车头实物对照，保留车门、轮拱、车灯与共用件位置。',25,75),
 ('B08','marine_chief_fp','第二关手臂','按手套与衣袖接缝配准。检查腕部和手指，保留磨损方向。',45,120),
 ('B09','m249','武器局部','先认图集含哪些部件再找实物，禁止把文件名直接当作整枪展开图。',45,120)]
start=time.perf_counter()
inventory=json.loads((ROOT/'out/texture-census/inventory.json').read_text(encoding='utf8'))
groups={Path(r['paths'][0]).stem:r for r in inventory}
logs=[(ROOT/'out/rd-058'/n).read_text(errors='ignore') for n in ['fire60.log','fight60.log']]
records=[]
with zipfile.ZipFile(ROOT/'input/mc2-105.zip') as z:
    packs={k:zipfile.ZipFile(io.BytesIO(z.read('GloftBPHP/data/'+k+'.pak'))) for k in ('2d','3d')}
for key,stem,name,brief,lo,hi in work:
    r=groups[stem]
    origin,path=r['paths'][0].split('/',1)
    b=packs[origin].read(path)
    if hashlib.sha256(b).hexdigest()!=r['sha256']:raise ValueError(stem)
    w,h=r['w'],r['h']
    if struct.unpack_from('<I',b,16)[0]&255 not in (24,25):raise ValueError(path)
    size=w*h*r['bpp']//8
    # BGRA returned by the decoder, RGBA used by the desktop renderer.
    data=texture2ddecoder.decode_pvrtc(b[52:52+size],w,h,r['bpp']==2)
    rgba=bytearray(data);rgba[0::4]=data[2::4];rgba[2::4]=data[0::4]
    fp=14695981039346656037
    for v in rgba:fp=((fp^v)*1099511628211)&0xffffffffffffffff
    fnv=f'{fp:016x}'
    mean=[round(statistics.fmean(rgba[k::4]),1) for k in range(4)]
    records.append(dict(id=key,owner='B' if key>='B03' else 'A',title=name,brief=brief,
        path=r['paths'][0],sha256=r['sha256'],side=w,alpha=r['alpha'],mean=mean,
        alpha_sha256=hashlib.sha256(rgba[3::4]).hexdigest() if r['alpha'] else None,
        fnv=fnv,load_logs=[n for n,txt in zip(['fire60','fight60'],logs) if fnv in txt],minutes=[lo,hi]))
if len({r['sha256'] for r in records})!=12:raise ValueError("duplicate")
(HERE/'tasks.json').write_text(json.dumps(records,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
print('scan_seconds',round(time.perf_counter()-start,3))
for r in records:print(r['id'],r['side'],r['mean'],r['fnv'],r['load_logs'])
