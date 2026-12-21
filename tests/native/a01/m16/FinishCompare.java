import java.awt.image.BufferedImage;
import java.nio.*;
import java.nio.file.*;
import javax.imageio.ImageIO;
import java.util.Locale;

class FinishCompare {
    static final int W=3840,H=2160;
    static int[] load(Path p)throws Exception{
        var a=new int[W*H];
        byte[] bytes=Files.readAllBytes(p);
        if(bytes.length!=4*W*H)throw new IllegalArgumentException(p.toString());
        ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().get(a);
        return a;
    }
    static void crop(Path p,int[][] frames,int x,int y,int w,int h)throws Exception{
        var image=new BufferedImage(w*frames.length,h,BufferedImage.TYPE_INT_RGB);
        for(int k=0;k<frames.length;k++)image.setRGB(w*k,0,w,h,frames[k],W*y+x,W);
        if(!ImageIO.write(image,"png",p.toFile()))throw new AssertionError("PNG");
    }
    static void scene(Path dir,String name,StringBuilder report)throws Exception{
        boolean still=name.equals("rifle");
        int[] a=load(dir.resolve(name+"-rail2.bin")),b=load(dir.resolve(name+"-finish2.bin"));
        int[][] pair={a,b};
        // The plate extends to x=3237 in the burst. Center its entire right end.
        int left=still?1790:1950,top=still?940:1040;
        crop(dir.resolve(name+"-0.png"),new int[][]{a},left,top,1360,1120);
        crop(dir.resolve(name+"-1.png"),new int[][]{b},left,top,1360,1120);
        crop(dir.resolve(name+"-plate.png"),pair,still?2220:2400,still?1680:1820,860,340);
        crop(dir.resolve(name+"-ring.png"),pair,still?1910:1880,still?1320:1420,480,520);
        crop(dir.resolve(name+"-hood.png"),pair,still?2080:2200,still?984:1040,700,790);
        // The old sample rectangle included (2589,1590), a point on the 553
        // faceplate (UV 47.35,714.08). Compare all measured rail pixels instead.
        int[] noRail=still?load(dir.resolve("rifle-material2.bin")):null;
        int railMask=0;
        if(still)for(int i=0;i<a.length;i++)if(noRail[i]!=a[i])railMask++;
        if(still && railMask<5000)throw new AssertionError("missing rail mask");
        int total=0,alpha=0,window=0,off=0,rail=0,x0=W,y0=H,x1=-1,y1=-1;
        long sum=0;
        for(int i=0;i<a.length;i++)if(a[i]!=b[i]){
            int x=i%W,y=i/W;
            total++;
            if((a[i]>>>24)!=(b[i]>>>24))alpha++;
            if(x>=2390&&x<2510&&y>=1190&&y<1310)window++;
            if(x<left||x>=left+1360||y<top||y>=top+1120)off++;
            if(still&&noRail[i]!=a[i])rail++;
            x0=Math.min(x0,x);x1=Math.max(x1,x);y0=Math.min(y0,y);y1=Math.max(y1,y);
            int d=0;
            for(int s=0;s<24;s+=8)d=Math.max(d,Math.abs((a[i]>>s&255)-(b[i]>>s&255)));
            sum+=d;
        }
        String line=String.format(Locale.ROOT,"%s pixels=%d meanPeak=%.3f bounds=%d,%d..%d,%d alpha=%d aperture=%d offCrop=%d railChanged=%s%n",
            name,total,sum/(double)Math.max(total,1),x0,y0,x1,y1,alpha,window,off,still?rail+"/"+railMask:"n/a");
        report.append(line);
        System.out.print(line);
        if(total<20000||alpha!=0||window!=0||off!=0||rail!=0)throw new AssertionError(line);
    }
    public static void main(String[] args)throws Exception{
        Path dir=Path.of(args[0]);
        StringBuilder report=new StringBuilder();
        scene(dir,"rifle",report);
        if(args.length>1&&args[1].equals("--still-only"))return;
        scene(dir,"burst",report);
        if(Files.mismatch(dir.resolve("pistol-base.bin"),dir.resolve("pistol-finish2.bin"))!=-1)
            throw new AssertionError("pistol mismatch");
        report.append("pistol frame 2375 identical\n");
        Files.writeString(dir.resolve("metrics.txt"),report);
    }
}
