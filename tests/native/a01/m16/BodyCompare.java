import java.awt.image.BufferedImage;
import java.nio.*;
import java.nio.file.*;
import java.util.Locale;
import javax.imageio.ImageIO;

class BodyCompare {
    static final int W=3840,H=2160;
    static int[] load(Path p)throws Exception{
        byte[] bytes=Files.readAllBytes(p);
        if(bytes.length!=4*W*H)throw new IllegalArgumentException(p.toString());
        var frame=new int[W*H];
        ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().get(frame);
        return frame;
    }
    static void crop(Path p,int x,int y,int w,int h,int[]... frames)throws Exception{
        if(x<0||y<0||x+w>W||y+h>H)throw new IllegalArgumentException("crop bounds");
        var out=new BufferedImage(w*frames.length,h,BufferedImage.TYPE_INT_RGB);
        for(int k=0;k<frames.length;k++)out.setRGB(k*w,0,w,h,frames[k],W*y+x,W);
        if(!ImageIO.write(out,"png",p.toFile()))throw new AssertionError("PNG");
    }
    static void measure(String name,int[] a,int[] b,StringBuilder report){
        int x0=W,y0=H,x1=-1,y1=-1,alpha=0,glass=0,buttons=0,n=0;
        long sum=0;
        boolean idle=name.startsWith("rifle");
        for(int i=0;i<W*H;i++)if(a[i]!=b[i]){
            int x=i%W,y=i/W;
            if(a[i]>>>24!=b[i]>>>24)alpha++;
            if(x>=2390&&x<2510&&y>=1190&&y<1310)glass++;
            if(idle ? (x>=2275&&x<2625&&y>=1390&&y<1550)
                    : (x>=2330&&x<2590&&y>=1485&&y<1620))buttons++;
            int d=0;
            for(int c=0;c<=16;c+=8)d=Math.max(d,Math.abs((a[i]>>c&255)-(b[i]>>c&255)));
            sum+=d;n++;
            x0=Math.min(x0,x);x1=Math.max(x1,x);y0=Math.min(y0,y);y1=Math.max(y1,y);
        }
        String line=String.format(Locale.ROOT,"%s pixels=%d meanPeak=%.3f bounds=%d,%d..%d,%d alpha=%d glass=%d buttons=%d%n",
            name,n,sum/(double)Math.max(1,n),x0,y0,x1,y1,alpha,glass,buttons);
        System.out.print(line);report.append(line);
        if(n<10000||alpha!=0||glass!=0||buttons!=0)throw new AssertionError(line);
    }
    static void compare(Path p,String name,StringBuilder report,boolean wear)throws Exception{
        boolean idle=name.equals("rifle");
        int[] a=load(p.resolve(name+(wear?"-palm2.bin":"-finish2.bin")));
        int[] b=load(p.resolve(name+(wear?"-wear2.bin":"-body2.bin")));
        int[] c=load(p.resolve(name+(wear?"-cuff2.bin":"-palm2.bin")));
        int x=idle?1640:1580,y=idle?940:1040;
        crop(p.resolve(name+"-0.png"),x,y,1540,1120,a);
        crop(p.resolve(name+"-1.png"),x,y,1540,1120,c);
        if(wear){
            int railX=idle?2220:2380,railY=idle?1470:1630;
            int sleeveX=idle?1560:1570,sleeveY=idle?1550:1700;
            crop(p.resolve(name+"-metal.png"),railX,railY,640,440,a,b);
            crop(p.resolve(name+"-cuff.png"),sleeveX,sleeveY,640,440,b,c);
            var pair=new BufferedImage(1280,880,BufferedImage.TYPE_INT_RGB);
            for(int k=0;k<2;k++){
                pair.setRGB(k*640,0,640,440,k==0?a:b,W*railY+railX,W);
                pair.setRGB(k*640,440,640,440,k==0?b:c,W*sleeveY+sleeveX,W);
            }
            if(!ImageIO.write(pair,"png",p.resolve(name+"-pair.png").toFile()))throw new AssertionError("PNG");
            measure(name+" metal",a,b,report);
            measure(name+" sleeve",b,c,report);
            int overlap=0,corner=0,outside=0;
            for(int i=0;i<a.length;i++){
                if(a[i]!=b[i] && b[i]!=c[i])overlap++;
                int sx=i%W,sy=i/W;
                if(a[i]!=b[i] && sy<1550){
                    if(!idle && sx>=2360 && sx<2405 && sy>=1400 && sy<1450)corner++;
                    else outside++;
                }
            }
            report.append(name+" overlap="+overlap+" lowerLeftSightEdge="+corner+" otherAboveRail="+outside+"\n");
            if(overlap!=0 || outside!=0)throw new AssertionError("unexpected wear footprint");
            return;
        }
        crop(p.resolve(name+"-guard.png"),idle?1920:1870,idle?1120:1180,460,500,a,b);
        crop(p.resolve(name+"-receiver.png"),2090,idle?1540:1580,670,580,a,b);
        crop(p.resolve(name+"-palm.png"),idle?1690:1710,idle?1240:1300,520,760,b,c);
        crop(p.resolve(name+"-pair.png"),idle?1750:1710,idle?1120:1240,740,920,a,c);
        measure(name+" body",a,b,report);
        measure(name+" glove",b,c,report);
    }
    public static void main(String[] args)throws Exception{
        Path dir=Path.of(args[0]);
        var report=new StringBuilder();
        boolean wear=java.util.Arrays.asList(args).contains("--wear");
        compare(dir,"rifle",report,wear);
        if(java.util.Arrays.asList(args).contains("--still-only"))return;
        compare(dir,"burst",report,wear);
        if(Files.mismatch(dir.resolve("pistol-base.bin"),dir.resolve(wear?"pistol-cuff2.bin":"pistol-palm2.bin"))!=-1)
            throw new AssertionError("pistol changed");
        report.append("pistol frame 2375 identical\n");
        Files.writeString(dir.resolve("metrics.txt"),report);
    }
}
