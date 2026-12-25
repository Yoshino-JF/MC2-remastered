"""Offline MC2 1.0.5 builder for the two files supplied in the local resource folder."""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_STORED
import hashlib
import os
import shutil
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
RES = ROOT.parent / "资源"
OUT = ROOT / "out" / "standalone"
SDK = ROOT / ".tools/sdk"
BT = SDK / "build-tools/37.0.0"
ANDROID = SDK / "platforms/android-37.0/android.jar"
KEY = ROOT / ".tools/runner-debug.jks"
BASE = ROOT / "out/MC2-Runner-v0.8.8-player.apk"
APK, DATA = RES / "mc2.apk", RES / "mc2.zip"
VERSION = "0.8.12-standalone"
ICON_SOURCE = "res/drawable/icon.png"
ICON = "res/mipmap/ic_launcher.png"
SOURCE = ROOT / "native/preview"
PLAN = ROOT / "out/rd-preview"
ELF = "assets/mc2/guest.bin"
PACK = "assets/mc2/data.bin"
MOVIE = "assets/mc2/opening.mp4"
IDENT = "assets/janfors-presents.mp4"
CPU = "lib/arm64-v8a/libretro_cpu.so"
PREVIEW = "lib/arm64-v8a/libretro_preview.so"
# build-candidate.ps1 -ShortCompare -Economy, without -TouchPreview.
STOCK = PLAN / "libretro_preview-stock.so"
INPUTS = {
    STOCK: "75007fd3db65c547b0e882f395446d24b94047d91aac03a23cb378ea7705b538",
    APK: "336735582978c5c670e2741815bd4ede57c880565a5791bebfebc9c95fc4a86d",
    DATA: "963723ed300dc91506ca471d30ada9cf303a1c144ebed37825fac9167f35a6a8",
    BASE: "f9282daa65befffa23ed91b2d4ac52f6361d981dddb5f2e69e3719fa96ba1bb8",
}
EXPECTED = {
    PACK: "1250b2ec0e146513dc1819b7a3e161425614d77d18c678182b44ee1b5aff633f",
    ELF: "a3a29a431edcb77400cb97c5024f2cc4773714279c47351c299e0a4249ab920c",
    MOVIE: "06987e08706ae12b92af7fca025720f069113ea8fe8255030a5f2437739444e1",
    IDENT: "2a555cb47713a09b22b73fd06a27f9c33c73389ae3820faaa78d092fe677e052",
}

def require(ok, message):
    if not ok:
        raise ValueError(message)

def digest(stream):
    sha = hashlib.sha256()
    for block in iter(lambda: stream.read(1024*1024), b""):
        sha.update(block)
    return sha.hexdigest()

def run(*args):
    result = subprocess.run([str(s) for s in args], cwd=ROOT, capture_output=True)
    if result.returncode:
        raise RuntimeError((result.stdout + result.stderr).decode("utf-8", "replace")[-2500:])
    return result.stdout.decode("utf-8", "replace")

def tool(name):
    found = shutil.which(name + ".exe")
    if not found:
        found = Path(os.environ.get("JAVA_HOME","")) / "bin" / (name+".exe")
    require(Path(found).is_file(), "找不到 JDK 工具 " + name)
    return found

def cert(apk):
    raw = run(tool("java"), "-jar", BT/"lib/apksigner.jar", "verify", "--print-certs", apk)
    digests = [s.split(": ")[-1] for s in raw.splitlines() if "certificate SHA-256 digest:" in s]
    require(len(digests)==1, "签名数量不匹配")
    return digests[0]

def compile_player(tmp):
    # Use LiveMenu's default JNI signatures. MC2 handles layout and hit testing.
    src = (SOURCE/"LiveMenu.java").read_text(encoding="utf-8")
    changes = {
        "boolean SHOW_INTRO=false;": "boolean SHOW_INTRO=true;",
        "boolean PLAYER=false;": "boolean PLAYER=true;",
        "boolean BUNDLED=false;": "boolean BUNDLED=true;",
        'PLAYER?"":TextureMenu.path(this));': '"");',
        "MC2 0.8.0": "MC2 " + VERSION,
    }
    for old,new in changes.items():
        require(src.count(old)==1, "兼容层接口已改变，请检查 " + old)
        src = src.replace(old,new)
    (tmp/"LiveMenu.java").write_text(src, encoding="utf-8")
    classes = tmp/"classes"
    classes.mkdir()
    sources = [SOURCE/(n+".java") for n in ("Preview","PreviewInput","StudioIntro","MenuInput","RenderMode","Warmup")]
    run(tool("javac"), "--release", "17", "-encoding","UTF-8","-classpath",ANDROID, "-d",classes,
        ROOT/"native/lab/CachedLibrary.java", PLAN/"PreviewPlan.java", tmp/"LiveMenu.java",
        ROOT/"native/standalone/Runner.java", *sources)
    run(tool("jar"),"--create","--file",tmp/"runner.jar","-C",classes,".")
    run(tool("java"),"-cp",BT/"lib/d8.jar","com.android.tools.r8.D8","--min-api","29",
        "--lib",ANDROID,"--output",tmp,tmp/"runner.jar")
    # Keep the original HD badge intact, including the source PNG's alpha.
    icon=tmp/ICON
    icon.parent.mkdir(parents=True)
    with ZipFile(APK) as original:
        icon.write_bytes(original.read(ICON_SOURCE))
    run(BT/"aapt2.exe","compile","--no-crunch","-o",tmp,icon)
    run(BT/"aapt2.exe","link","-I",ANDROID,"--manifest",ROOT/"native/standalone/AndroidManifest.xml",
        tmp/"mipmap_ic_launcher.png.flat","-o",tmp/"raw.apk")
    # Keep host checks out of classes.dex.
    run(tool("javac"),"--release","17","-encoding","UTF-8","-classpath",classes,
        "-d",classes,ROOT/"tests/native/BundledInputTest.java")

def assemble(tmp):
    with ZipFile(APK) as app, ZipFile(DATA) as game, ZipFile(BASE) as base, \
         ZipFile(tmp/"raw.apk","a",compression=ZIP_STORED) as out:
        out.write(tmp/"classes.dex","classes.dex")
        for name in [CPU,IDENT]:
            out.writestr(name,base.read(name))
        out.write(STOCK,PREVIEW)
        out.writestr(ELF,app.read("lib/armeabi-v7a/libsandstorm2.so"))
        with game.open("GloftBPHP/data/intro/logo.mp4") as src,out.open(MOVIE,"w") as dst:
            shutil.copyfileobj(src,dst,1024*1024)
        # The native runtime addresses this exact byte order. Stream from the
        # two supplied inputs, not from an unrelated test or device cache.
        with out.open(PACK,"w") as dst:
            pos = 0
            for row in (PLAN/"ranges.tsv").read_text(encoding="utf-8").splitlines():
                name,size,first,count,offset = row.split("\t")
                require(int(first)==0 and int(offset)==pos and int(size)==int(count)==game.getinfo(name).file_size,
                        "错误的资源范围 " + name)
                with game.open(name) as src:
                    shutil.copyfileobj(src,dst,1024*1024)
                pos += int(count)
            require(pos==328343510, "原版数据不完整")
    run(BT/"zipalign.exe","-P","16","4",tmp/"raw.apk",tmp/"aligned.apk")
    run(tool("java"),"-jar",BT/"lib/apksigner.jar","sign","--ks",KEY,"--ks-pass","pass:android",
        "--out",tmp/"signed.apk",tmp/"aligned.apk")

def verify(tmp):
    apk=tmp/"signed.apk"
    require(cert(BASE)==cert(apk),"签名和 0.8.8 不一致")
    run(BT/"zipalign.exe","-c","-P","16","4",apk)
    info=run(BT/"aapt.exe","dump","badging",apk)
    for field in ["name='local.mc2.runner'", "versionCode='46'", f"versionName='{VERSION}'",
                  f"application: label='MC2' icon='{ICON}'",
                  "launchable-activity: name='local.mc2.runner.Runner'", "native-code: 'arm64-v8a'"]:
        require(field in info,"安装包清单不匹配 " + field)
    require("uses-permission:" not in info, "出现额外权限")
    with ZipFile(apk) as z, ZipFile(BASE) as base:
        with ZipFile(APK) as original:
            require(z.read(ICON)==original.read(ICON_SOURCE),"原版 HD 图标不匹配")
        require(len(set(z.namelist()))==len(z.namelist()), "重复条目")
        require({k for k in z.namelist() if k.startswith("assets/")}==set(EXPECTED),"资源列表异常")
        for name,sha in EXPECTED.items():
            require(z.getinfo(name).compress_type==ZIP_STORED,name+" 不可直接映射")
            with z.open(name) as f:
                require(digest(f)==sha,"数据校验失败 " + name)
        require(z.read(CPU)==base.read(CPU),"CPU 运行库不一致")
        renderer=z.read(PREVIEW)
        require(hashlib.sha256(renderer).hexdigest()==INPUTS[STOCK],"原版操作界面运行库不一致")
        require(b"(IIJ)J" in renderer and b"(IIJZ)J" not in renderer,"触控回调签名不匹配")
        dex=z.read("classes.dex")
        for marker in (b"controlSizes", b"buttonSizes", b"saveButtonSizes"):
            require(marker not in dex and marker not in renderer,"残留自制按键缩放 " + marker.decode())
        for marker in (b"mc2/data.bin", b"mc2/guest.bin", b"mc2/opening.mp4"):
            require(marker in dex, "缺少启动标记 " + marker.decode())
        require(b"Landroid/webkit/WebView;" not in dex,"出现旧导入页")
        with apk.open("rb") as raw:
            header=z.getinfo(PACK).header_offset
            raw.seek(header+26)
            name_len,extra=struct.unpack("<HH",raw.read(4))
            offset=header+30+name_len+extra
        require(offset%4==0,"数据起点未对齐")
    print(run(tool("java"),"-ea","-cp",tmp/"classes","local.retrodroid.lab.BundledInputTest",apk,offset).strip())

def main():
    print("[1/5] 校验资源和 0.8.8 兼容层")
    for file,sha in INPUTS.items():
        with file.open("rb") as stream:
            require(digest(stream)==sha, "文件不匹配 " + str(file))
    for file in (ANDROID,KEY,PLAN/"PreviewPlan.java",PLAN/"ranges.tsv"):
        require(file.is_file(),"缺少本地依赖 "+str(file))
    OUT.mkdir(parents=True,exist_ok=True)
    require(shutil.disk_usage(OUT).free>=1400*1024*1024,"请为构建预留 1.4 GiB 空间")
    with TemporaryDirectory(prefix="mc2-build-",dir=OUT) as folder:
        tmp=Path(folder)
        print("[2/5] 编译离线启动入口")
        compile_player(tmp)
        print("[3/5] 写入游戏数据和片头，执行对齐与签名")
        assemble(tmp)
        print("[4/5] 验证签名、内容和无缓存读取")
        verify(tmp)
        apk=tmp/"signed.apk"
        with apk.open("rb") as src:
            sha=digest(src)
        dest=OUT/f"MC2-{VERSION}.apk"
        number=1
        while dest.exists():
            number+=1
            dest=OUT/f"MC2-{VERSION}-{number}.apk"
        apk.rename(dest)
        print("[5/5] 打包完成",dest)
        print("SHA-256",sha)

if __name__=="__main__":
    try:
        main()
    except Exception as exc:
        print("打包失败",exc,file=sys.stderr)
        sys.exit(1)
