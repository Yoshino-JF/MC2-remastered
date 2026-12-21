import java.nio.file.*;
import java.util.*;
import java.util.regex.*;
import java.awt.image.BufferedImage;
import javax.imageio.ImageIO;

class SequenceReport {
    static Path dir;
    static final int W=1280,H=720;
    static final String[] modes={"base","filter","aa","both"};
    static final StringBuilder report=new StringBuilder();
    static int fallbackFailures=0;
    static void require(boolean ok,String why){if(!ok)throw new AssertionError(why);}
    static void log(String format,Object... args){report.append(String.format(Locale.ROOT,format,args)).append('\n');}
    record Frame(int number,int applied,int world,int aa,long ns){}
    static final Frame[][] data=new Frame[4][4401];
    static String reference;
    static void load(int m)throws Exception{
        String mode=modes[m],s=Files.readString(dir.resolve(mode+".log")).replace("\r","");
        Matcher pass=Pattern.compile("PASS GLES2 frames=4400 .*? programs=\\d+").matcher(s);
        require(pass.find()&&s.contains("SUMMARY mode="+m+" samples=650 "),"incomplete "+mode);
        if(m==0)reference=pass.group();
        require(reference.equals(pass.group()),"script diverged "+mode+" "+pass.group());
        Matcher rows=Pattern.compile("(?m)^SEQ (\\d+) (\\d+) ([01]) ([01]) (\\d+)\\r?$").matcher(s);
        int next=3751,total=0;
        while(rows.find()){
            int i=Integer.parseInt(rows.group(1));
            require(i==next++&&i<=4400,"frame sequence "+mode);
            Frame f=new Frame(i,Integer.parseInt(rows.group(2)),Integer.parseInt(rows.group(3)),
                Integer.parseInt(rows.group(4)),Long.parseLong(rows.group(5)));
            data[m][i]=f;total+=f.applied;
            require(f.ns>0&&(f.aa==0||(m&2)!=0)&&(f.applied==0||(m&1)!=0),"invalid flags "+mode+" "+i);
            require(f.applied==0||f.world==1,"filter outside a confirmed scene "+mode+" "+i);
            if(i>4370)require(f.aa==0&&f.applied==0,"disabled "+mode);
            if(m>1)require(f.aa==data[1][i].world&&f.world==data[1][i].world,"scene mismatch "+i);
            if(m==3)require(f.applied==data[1][i].applied,"filter mismatch "+i);
        }
        require(next==4401&&s.contains(" applied="+total+" restored="+total+"\n"),"draw restoration "+mode);
        require((total>0)==((m&1)!=0),"empty filter "+mode);
        log("%s restored=%d",mode,total);
    }
    static void window(String label,int lo,int hi){
        for(int m=0;m<4;m++){
            long[] times=new long[hi-lo+1];int af=0,aa=0,slow=0,unknown=0;
            for(int i=lo;i<=hi;i++){
                Frame f=data[m][i];times[i-lo]=f.ns;
                if(f.applied>0){af++;if(f.world==0)unknown++;}
                aa+=f.aa;if(f.ns>16666667)slow++;
            }
            Arrays.sort(times);int n=times.length;
            log("%-7s %-6s N=%d median=%.3fms P95=%.3fms >16.67ms=%d AFframes=%d AAframes=%d AFwithoutScene=%d",
                label,modes[m],n,(times[(n-1)/2]+times[n/2])/2e6,times[(95*n+99)/100-1]/1e6,slow,af,aa,unknown);
        }
    }
    static byte[] read(String tag)throws Exception{
        byte[] a=Files.readAllBytes(dir.resolve(tag+".rgba"));require(a.length==4*W*H,"size "+tag);return a;
    }
    static void image(String tag,byte[] a)throws Exception{
        var im=new BufferedImage(W,H,BufferedImage.TYPE_INT_RGB);
        int[] rgb=new int[W*H];
        for(int i=0;i<rgb.length;i++){
            int j=i*4;rgb[(H-1-i/W)*W+i%W]=(a[j]&255)<<16|(a[j+1]&255)<<8|(a[j+2]&255);
        }
        im.setRGB(0,0,W,H,rgb,0,W);require(ImageIO.write(im,"png",dir.resolve(tag+".png").toFile()),"png");
    }
    static void compare(int i)throws Exception{
        byte[][] pixels=new byte[4][];
        for(int m=0;m<4;m++){
            String tag=modes[m]+"-"+i;byte[] a=read(tag);pixels[m]=a;
            image(tag,a);
            if(m==0)continue;
            Frame f=data[m][i];
            byte[] prior=pixels[m==3?1:0];
            byte[] mask=f.aa==1?read(tag+"-mask"):null;
            if(mask!=null)require(Arrays.equals(prior,read(tag+"-source")),"source diverged "+tag);
            int protectedN=0,changed=0;
            for(int j=0;j<a.length;j+=4){
                boolean diff=a[j]!=prior[j]||a[j+1]!=prior[j+1]||a[j+2]!=prior[j+2]||a[j+3]!=prior[j+3];
                if(diff)changed++;
                if(mask!=null){
                    if(a[j+3]!=prior[j+3])throw new AssertionError("alpha "+tag);
                    if(mask[j]!=0||mask[j+1]!=0){
                        if(diff)throw new AssertionError("protected "+tag+" at "+j/4);
                        protectedN++;
                    }
                }
            }
            boolean enabled=m==1?f.applied>0:f.aa==1;
            if(!enabled&&changed!=0){
                fallbackFailures++;
                log("FAIL bypass diverged %s pixels=%d",tag,changed);
            }
            if(mask!=null)require(protectedN>0&&changed>0,"empty AA "+tag);
            if(i==3900||i==4309||i==4359)require(enabled&&changed>0,"oil inactive "+tag);
            if(i==4020||i==4400)require(!enabled,"fallback active "+tag);
            if(i==4400)require(Arrays.equals(a,pixels[0]),"final restore "+tag);
            log("%d %s vs %s changed=%d AAprotected=%d",i,modes[m],m==3?"filter":"base",changed,protectedN);
        }
    }
    public static void main(String[] args)throws Exception{
        dir=Path.of(args[0]);
        for(int i=0;i<4;i++)load(i);
        window("hold",3801,3959);window("fire",3961,4140);
        window("turn",4201,4370);window("active",4283,4370);window("off",4371,4400);
        for(int i:new int[]{3900,4020,4210,4260,4309,4359,4400})compare(i);
        System.out.print(report);
        Files.writeString(dir.resolve("sequence.txt"),report.toString());
        require(fallbackFailures==0,"fallback output differences: "+fallbackFailures);
    }
}
