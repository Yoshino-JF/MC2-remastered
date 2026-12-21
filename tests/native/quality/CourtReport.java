import java.awt.image.BufferedImage;
import java.nio.file.*;
import java.util.*;
import javax.imageio.ImageIO;

class CourtReport {
    static final int W=1218,H=560;
    static void check(boolean ok,String what){if(!ok)throw new AssertionError(what);}
    static byte[] read(Path f)throws Exception{
        byte[] b=Files.readAllBytes(f);check(b.length==4*W*H,f.toString());return b;
    }
    static boolean same(byte[] a,byte[] b,int i){
        return a[i]==b[i]&&a[i+1]==b[i+1]&&a[i+2]==b[i+2]&&a[i+3]==b[i+3];
    }
    static List<String> events;
    static void run(Path d,String mode,byte[] base,byte[] off)throws Exception{
        var log=Files.readAllLines(d.resolve(mode+".log"));
        var trace=log.stream().filter(l->l.matches("^(SESSION|PAD|STAMP|LOAD|INPUT|AUDIO) .*")).toList();
        check(trace.stream().anyMatch(l->l.startsWith("SESSION save=65 ")&&l.endsWith("missing=0 errors=0")),"session");
        if(events==null)events=trace;
        check(trace.equals(events),"event drift "+mode);
        check(Arrays.equals(read(d.resolve(mode+"-source.rgba")),base),"source drift "+mode);
        check(Arrays.equals(read(d.resolve(mode+".bin")),off),"off drift "+mode);
        var rows=log.stream().filter(l->l.startsWith("COURT ")).toList();
        check(rows.size()==60,"sample count");
        long[] ns=new long[60];int active=0;
        for(int i=0;i<60;i++){
            var fields=rows.get(i).split(" ");
            check(Integer.parseInt(fields[1])==1970+i,"frame");
            active+=Integer.parseInt(fields[2]);ns[i]=Long.parseLong(fields[3]);
        }
        Arrays.sort(ns);
        System.out.printf(Locale.ROOT,"%s active=%d/60 median=%.3fms p95=%.3fms %s%n",mode,active,
            (ns[29]+ns[30])/2e6,ns[56]/1e6,log.stream().filter(l->l.startsWith("PASS GLES2 frames=2040 ")).findFirst().orElseThrow());
    }
    public static void main(String[] args)throws Exception{
        Path d=Path.of(args[0]),p=Path.of(args[1]);
        check(Files.mismatch(d.resolve("inputs.json"),p.resolve("inputs.json"))<0,"inputs");
        var base=read(d.resolve("base-source.rgba"));var off=read(d.resolve("base.bin"));
        run(d,"base",base,off);run(d,"fx",base,off);run(p,"probe",base,off);
        var ref=read(Path.of(args[2]));var scene=read(p.resolve("probe-scene.rgba"));
        var mask=read(p.resolve("probe-mask.rgba"));var result=read(p.resolve("probe-result.rgba"));
        int overlay=0,protectedCount=0,diff=0,caption=0,objective=0,hud=0;
        var src=new BufferedImage(W,H,BufferedImage.TYPE_INT_RGB);
        var dst=new BufferedImage(W,H,BufferedImage.TYPE_INT_RGB);
        for(int i=0;i<base.length;i+=4){
            int x=i/4%W,y=H-1-i/4/W,j=4*(y*W+x);
            check(base[i]==ref[j+2]&&base[i+1]==ref[j+1]&&base[i+2]==ref[j],"mainline RGB");
            boolean over=!same(base,scene,i),changed=!same(base,result,i);
            check(over==(mask[i]!=0),"overlay classification");
            check(base[i+3]==result[i+3],"alpha");
            if(over||mask[i+1]!=0){protectedCount++;check(!changed,"protected pixel");}
            if(over){
                overlay++;
                if(y>=478&&y<514&&x>=395&&x<890)caption++;
                if(y>=90&&y<125&&x>=385&&x<785)objective++;
                if(y<60&&x>=935)hud++;
            }
            if(changed)diff++;
            src.setRGB(x,y,rgb(base,i));dst.setRGB(x,y,rgb(result,i));
        }
        check(diff>0&&caption>0&&objective>0&&hud>0,"empty view");
        System.out.printf("mainlineRGB=%d overlay=%d captionROI=%d objectiveROI=%d ammoROI=%d protected=%d leaks=0 changed=%d off=identical events=identical%n",
            W*H,overlay,caption,objective,hud,protectedCount,diff);
        ImageIO.write(src,"png",p.resolve("original.png").toFile());
        ImageIO.write(dst,"png",p.resolve("diagnostic.png").toFile());
    }
    static int rgb(byte[] p,int i){return (p[i]&255)<<16|(p[i+1]&255)<<8|(p[i+2]&255);}
}
