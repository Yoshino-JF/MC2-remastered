import java.awt.image.BufferedImage;
import java.io.IOException;
import java.nio.*;
import java.nio.file.*;
import java.util.Locale;
import javax.imageio.ImageIO;

class Compare {
    static final int W=3840,H=2160;
    static int[] read(Path file)throws Exception{
        byte[] a=Files.readAllBytes(file);
        if(a.length!=W*H*4)throw new IOException("Not a UHD frame "+file);
        int[] pixels=new int[W*H];
        ByteBuffer.wrap(a).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().get(pixels);
        return pixels;
    }
    static void crop(int[] pixels,Path path,int x,int y,int w,int h)throws Exception{
        var b=new BufferedImage(w,h,BufferedImage.TYPE_INT_RGB);
        b.setRGB(0,0,w,h,pixels,y*W+x,W);
        if(!ImageIO.write(b,"png",path.toFile()))throw new IOException("PNG");
    }
    static int peak(int a,int b){
        int d=0;
        for(int s=0;s<24;s+=8)d=Math.max(d,Math.abs((a>>s&255)-(b>>s&255)));
        return d;
    }
    static String measure(int[] a,int[] b,String tag,boolean panel,boolean idle){
        int n=0,aperture=0,spill=0,largest=0,spillPeak=0,x0=W,y0=H,x1=0,y1=0;
        long sum=0;
        int[] box=idle?new int[]{2245,1094,2650,1652}:new int[]{2290,1124,2790,1802};
        if(!panel)box=new int[]{1550,800,3839,2159};
        for(int i=0;i<a.length;i++)if(a[i]!=b[i]){
            int x=i%W,y=i/W,d=peak(a[i],b[i]);
            if((a[i]>>>24)!=(b[i]>>>24))throw new AssertionError("alpha changed "+i);
            if(x>=2390&&x<2510&&y>=1190&&y<1310)aperture++;
            if(x<box[0]||x>box[2]||y<box[1]||y>box[3]){spill++;spillPeak=Math.max(spillPeak,d);}
            n++;sum+=d;largest=Math.max(largest,d);
            x0=Math.min(x0,x);x1=Math.max(x1,x);y0=Math.min(y0,y);y1=Math.max(y1,y);
        }
        String s=String.format(Locale.ROOT,"%s changed=%d averagePeak=%.3f max=%d rect=%d,%d..%d,%d aperture=%d outside=%d outsidePeak=%d",
                tag,n,sum/(double)Math.max(n,1),largest,x0,y0,x1,y1,aperture,spill,spillPeak);
        System.out.println(s);
        if(aperture!=0||n<10000)throw new AssertionError("aperture or coverage "+tag);
        if(spill>0)throw new AssertionError("pixels outside the diagnostic rectangle in "+tag);
        return s;
    }
    public static void main(String[] args)throws Exception{
        Path folder=Path.of(args[0]);
        var report=new StringBuilder();
        for(String scene:new String[]{"rifle","burst"}){
            boolean idle=scene.equals("rifle");
            int[][] frames=new int[3][];
            String[] names={"sharp2","panel2","material2"};
            int left=idle?1730:1810,top=idle?900:960;
            for(int j=0;j<names.length;j++){
                String stem=scene+"-"+names[j];
                frames[j]=read(folder.resolve(stem+".bin"));
                crop(frames[j],folder.resolve(stem+".png"),left,top,1830,1200);
            }
            report.append(measure(frames[0],frames[1],scene+" panel",true,idle)).append('\n');
            report.append(measure(frames[1],frames[2],scene+" material",false,idle)).append('\n');
            var pair=new BufferedImage(1600,800,BufferedImage.TYPE_INT_RGB);
            int offset=(idle?1180:1280)*W+(idle?2120:2200);
            for(int j=0;j<2;j++)pair.setRGB(j*800,0,800,800,frames[j*2],offset,W);
            ImageIO.write(pair,"png",folder.resolve(scene+"-pair.png").toFile());
        }
        if(Files.mismatch(folder.resolve("pistol-base.bin"),folder.resolve("pistol-material2.bin"))!=-1)
            throw new AssertionError("pistol changed");
        report.append("pistol frame 2375 identical\n");
        Files.writeString(folder.resolve("metrics.txt"),report);
    }
}
