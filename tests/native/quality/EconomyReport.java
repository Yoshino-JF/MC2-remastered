import java.nio.file.*;
import java.util.*;
import java.awt.image.BufferedImage;
import javax.imageio.ImageIO;

// Compare the same checkpoint with the archived layer probe. Translucent
// overlays legitimately show a different background when textures change.
class EconomyReport {
    static final int W=1218,H=560;
    static byte[] read(Path f)throws Exception{
        var b=Files.readAllBytes(f);
        if(b.length!=W*H*4)throw new AssertionError(f);
        return b;
    }
    static int rgb(byte[] p,int i){return (p[i]&255)<<16|(p[i+1]&255)<<8|(p[i+2]&255);}
    public static void main(String[] args)throws Exception{
        var d=Path.of(args[0]);var archive=Path.of(args[1]);
        var base=read(d.resolve("base.rgba"));
        var scene=read(archive.resolve("probe-scene.rgba"));
        if(!Arrays.equals(base,read(archive.resolve("probe-source.rgba"))))throw new AssertionError("different reference");
        List<String> events=null;
        byte[] control=null;
        for(String mode:List.of("base","cold","warm","hot")){
            if(!Files.exists(d.resolve(mode+".log")))continue;
            var log=Files.readAllLines(d.resolve(mode+".log"));
            var trace=log.stream().filter(l->l.matches("^(SESSION|PAD|STAMP|LOAD|INPUT|AUDIO) .*")).toList();
            if(trace.stream().noneMatch(l->l.startsWith("SESSION save=65 ")&&l.endsWith("missing=0 errors=0"))||
               events!=null&&!events.equals(trace))throw new AssertionError("events "+mode);
            events=trace;
            var frame=read(d.resolve(mode+".rgba"));
            var img=new BufferedImage(W,H,BufferedImage.TYPE_INT_RGB);
            int diff=0,overlay=0,white=0,whiteDiff=0,caption=0,objective=0,ammo=0,max=0;
            long sum=0;
            for(int i=0;i<frame.length;i+=4){
                int x=i/4%W,y=H-1-i/4/W;
                int a=rgb(base,i),b=rgb(frame,i);
                img.setRGB(x,y,b);
                if(a!=b){
                    diff++;
                    for(int j=i;j<i+3;j++){
                        int delta=Math.abs((base[j]&255)-(frame[j]&255));
                        max=Math.max(max,delta);sum+=delta;
                    }
                }
                if(a==rgb(scene,i))continue;
                if(a!=b)overlay++;
                if(a!=0xffffff)continue;
                white++;
                if(a!=b)whiteDiff++;
                if(y>=478&&y<514&&x>=395&&x<890)caption++;
                if(y>=90&&y<125&&x>=385&&x<785)objective++;
                if(y<60&&x>=935)ammo++;
            }
            ImageIO.write(img,"png",d.resolve(mode+".png").toFile());
            if(Files.exists(d.resolve(mode+".hud"))){
                var isolated=read(d.resolve(mode+".hud"));
                if(control==null)control=isolated;
                if(!Arrays.equals(isolated,control))throw new AssertionError("HUD drift "+mode);
                int sub=0,obj=0,weapon=0,gray=0;
                for(int i=0;i<isolated.length;i+=4){
                    int x=i/4%W,y=H-1-i/4/W;
                    img.setRGB(x,y,rgb(isolated,i));
                    if(rgb(isolated,i)==0x808080){gray++;continue;}
                    if(y>=478&&y<514&&x>=395&&x<890)sub++;
                    if(y>=90&&y<125&&x>=385&&x<785)obj++;
                    if(y<60&&x>=935)weapon++;
                }
                if(gray<W*H/3||sub==0||obj==0||weapon==0)throw new AssertionError("empty HUD sample");
                ImageIO.write(img,"png",d.resolve(mode+"-hud.png").toFile());
                System.out.printf("%s HUD gray=%d captionROI=%d objectiveROI=%d ammoROI=%d%n",mode,gray,sub,obj,weapon);
            }
            System.out.printf(Locale.ROOT,"%s changed=%d overlayChanged=%d white=%d whiteChanged=%d caption=%d objective=%d ammo=%d MAE=%.4f max=%d%n",
                mode,diff,overlay,white,whiteDiff,caption,objective,ammo,sum/(double)(W*H*3),max);
            if(white==0||whiteDiff!=0)throw new AssertionError("white overlay "+mode);
        }
        System.out.println("PASS reference, session events and solid white overlay samples");
    }
}
