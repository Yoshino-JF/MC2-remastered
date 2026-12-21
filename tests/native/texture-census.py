"""Read MC2 1.0.5 local resource metadata and build an offline workload calculator.
No texture is exported. Run from project root: py -B tests/native/texture-census.py
"""
import collections
import hashlib
import io
import json
from pathlib import Path
import re
import struct
import zipfile
import zlib

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "out" / "texture-census"
DATA = "GloftBPHP/data/"
C = collections.Counter


def require(test, context):
    if not test:
        raise ValueError(context)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def pvr(b):
    h = struct.unpack_from("<13I", b)
    require(h[0] == 52 and b[44:48] == b"PVR!" and h[5]+52 == len(b), "invalid PVR header")
    return dict(w=h[2], h=h[1], bpp=h[6], levels=h[3]+1, alpha=bool(h[10]), size=h[5])


def category(path, meta):
    root, name = path.split("/")[0], path.lower().split("/")[-1]
    if not meta["size"]:
        return "empty"
    if re.search(r"ligh(?:t|ting)?map|_ao\b|envmap|untextured|checker|sphere_normal|^shadow", name):
        return "data"
    if root == "effects" or re.search(r"additive|glow|water|muzzle|flashbang|red_dot|grenade(?:dust|.*debree)", name):
        return "fx"
    if root == "weapons" and re.fullmatch(r"(?:weapons|weapon_atlas)_\d+\.tga", name):
        return "atlas"
    if root == "weapons" or (root=="characters" and "/fp/" in path):
        return "close"
    if root in ("characters","vehicles"):
        return "cast"
    if root in ("menus","skybox") or re.match(r"^(mission|multi)\d+\.tga$",name):
        return "sky"
    if meta["alpha"] or re.search("alpha|1bit|8bit|decal|glass|wire_|vegetation", name):
        return "cut"
    return "world"


def swf_tags(d):
    require(d[:3] == b"FWS" and len(d) == struct.unpack_from("<I", d, 4)[0], "expected uncompressed SWF")
    offset = 8+(5+4*(d[8] >> 3)+7)//8+4
    while offset < len(d):
        value = struct.unpack_from("<H", d, offset)[0]
        offset += 2
        code, length = value >> 6, value & 63
        if length == 63:
            length = struct.unpack_from("<I", d, offset)[0]
            offset += 4
        require(offset+length <= len(d), "SWF tag overflow")
        yield code, d[offset:offset+length]
        offset += length
        if code == 0:
            break
    require(offset == len(d) and code == 0, "SWF end tag")


def collect():
    rows, refs = {}, set()
    def entry(path, payload, group, meta):
        digest = sha(payload)
        row = rows.setdefault(digest, dict(sha256=digest, group=group, paths=[], **meta))
        require((row["w"],row["h"]) == (meta["w"],meta["h"]), path)
        row["paths"].append(path)

    with zipfile.ZipFile(ROOT/"input/mc2-105.zip") as z:
        index = re.findall(rb"[a-zA-Z0-9_./-]+\.tga", z.read(DATA+"Res.array"), re.I)
        expected = {s.decode().lower() for s in index}
        for name in ["3d", "2d"]:
            with zipfile.ZipFile(io.BytesIO(z.read(DATA+name+".pak"))) as p:
                for item in p.infolist():
                    path = item.filename
                    if not path.lower().endswith(".tga"):
                        continue
                    b = p.read(item)
                    meta = pvr(b)
                    refs.add(("data/3d/" if name=="3d" else "data/2d/sprites/")+path.lower())
                    entry(name+"/"+path,b,category(path,meta) if name=="3d" else "ui",meta)
        require(refs == expected and len(index) == len(refs), "Res.array mismatch")
        for path in z.namelist():
            if not path.endswith(".swf"):
                continue
            for code,b in swf_tags(z.read(path)):
                if code in (6,20,21,35,90):
                    raise ValueError("Unexpected bitmap tag "+str(code))
                if code not in (36,200):
                    continue
                ident = int.from_bytes(b[:2], "little")
                if code==200:  # This build embeds a PVR after 11 bytes of metadata.
                    payload = b[11:]
                    meta = pvr(payload)
                else:
                    fmt,w,h = struct.unpack_from("<BHH",b,2)
                    decoded = zlib.decompress(b[7:])
                    require(fmt==5 and len(decoded)==4*w*h,path)
                    payload = b[2:7]+decoded
                    meta = dict(w=w,h=h,bpp=32,levels=1,alpha=True,size=len(b)-7)
                entry(f"swf/{Path(path).name}#{ident}",payload,"ui",meta)
    with zipfile.ZipFile(ROOT/"input/mc2-105.apk") as apk:
        for path in apk.namelist():
            if path.lower().endswith(".png"):
                b=apk.read(path)
                require(b[:8]==b"\x89PNG\r\n\x1a\n",path)
                w,h=struct.unpack_from(">II",b,16)
                entry("apk/"+path,b,"apk",dict(w=w,h=h,size=len(b)))
    return list(rows.values())


def main():
    rows=collect()
    raw=C(p.split("/")[0] for r in rows for p in r["paths"])
    unique=C(r["paths"][0].split("/")[0] for r in rows)
    groups=C(r["group"] for r in rows)
    three=[r for r in rows if r["paths"][0].startswith("3d/")]
    print("raw",dict(raw),"unique",dict(unique),"groups",dict(groups))
    print("3D",len(three),"pixels",sum(r["w"]*r["h"] for r in three if r["size"]),
          "duplicates",sum(len(r["paths"])>1 for r in three),"dimensions",dict(C(r["w"] for r in three)))
    print("3D roots",dict(C(r["paths"][0].split("/")[1] for r in three)))
    print("3D flags",dict(C((r["group"],r["alpha"]) for r in three)))
    print("lightmaps",sum(any(re.search("ligh(?:t|ting)?map",p,re.I) for p in r["paths"]) for r in three))
    print("combined",len(rows),"indexed",sum(raw.values()),"empty",groups["empty"])
    OUT.mkdir(parents=True, exist_ok=True)
    data=json.dumps(rows,ensure_ascii=False,separators=(",",":"))
    (OUT/"inventory.json").write_text(data,encoding="utf-8")
    template=Path(__file__).with_name("texture-budget.html")
    if template.exists():
        html=template.read_text(encoding="utf-8").replace("__CENSUS__",data.replace("<",r"\u003c"))
        (OUT/"index.html").write_text(html,encoding="utf-8")


if __name__=="__main__":
    main()
