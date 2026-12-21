import java.awt.image.BufferedImage;
import java.nio.*;
import java.nio.file.*;
import java.util.Locale;
import javax.imageio.ImageIO;

class RailCompare {
    static final int W=3840,H=2160;
    static int[] read(Path path)throws Exception{
        byte[] data=Files.readAllBytes(path);
        if(data.length!=W*H*4)throw new IllegalStateException("unexpected frame size");
        int[] frame=new int[W*H];
        ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().get(frame);
        return frame;
    }
    static void write(BufferedImage image,Path path)throws Exception{
        if(!ImageIO.write(image,"png",path.toFile()))throw new IllegalStateException("PNG unavailable");
    }
    static void compare(Path base,String shot,StringBuilder report)throws Exception{
        boolean idle=shot.equals("rifle");
        int[][] frame={read(base.resolve(shot+"-material2.bin")),read(base.resolve(shot+"-rail2.bin"))};
        int x0=W,y0=H,x1=-1,y1=-1,total=0,peak=0,window=0,outside=0;
        int[] box=idle?new int[]{2250,1510,2840,1840}:new int[]{2330,1600,3040,2060};
        long sum=0;
        for(int i=0;i<W*H;i++){
            int a=frame[0][i],b=frame[1][i];
            if(a==b)continue;
            int x=i%W,y=i/W,change=0;
            for(int c=0;c<24;c+=8)change=Math.max(change,Math.abs((a>>c&255)-(b>>c&255)));
            if((a>>>24)!=(b>>>24))throw new AssertionError("alpha");
            if(x>=2390&&x<2510&&y>=1190&&y<1310)window++;
            if(x<box[0]||x>box[2]||y<box[1]||y>box[3])outside++;
            x0=Math.min(x0,x);y0=Math.min(y0,y);x1=Math.max(x1,x);y1=Math.max(y1,y);
            peak=Math.max(change,peak);sum+=change;total++;
        }
        String line=String.format(Locale.ROOT,"%s pixels=%d meanPeak=%.3f peak=%d bounds=%d,%d..%d,%d aperture=%d outside=%d%n",
            shot,total,sum/(double)Math.max(total,1),peak,x0,y0,x1,y1,window,outside);
        System.out.print(line);report.append(line);
        int x=idle?2170:2280,y=idle?1370:1510;
        var pair=new BufferedImage(1560,560,BufferedImage.TYPE_INT_RGB);
        for(int k=0;k<2;k++){
            pair.setRGB(780*k,0,780,560,frame[k],y*W+x,W);
            var full=new BufferedImage(1360,1120,BufferedImage.TYPE_INT_RGB);
            full.setRGB(0,0,1360,1120,frame[k],(idle?940:1040)*W+(idle?1790:1850),W);
            write(full,base.resolve(shot+"-"+k+".png"));
        }
        write(pair,base.resolve(shot+"-pair.png"));
        if(total<5000||window>0||outside>0)throw new AssertionError(line);
    }
    public static void main(String[] args)throws Exception{
        var base=Path.of(args[0]);
        var report=new StringBuilder();
        byte[] masks=Files.readAllBytes(base.resolve("coverage.bin"));
        if(masks.length!=3*1024*1024)throw new AssertionError("incomplete UV masks");
        for(int y=126;y<144;y++)for(int x=183;x<338;x++){
            int i=1024*y+x;
            if(masks[i]!=1||masks[i+1048576]!=0||masks[i+2097152]!=1)
                throw new AssertionError("shared or uncovered rail texel "+x+","+y);
        }
        report.append("UV 2790 active texels, 0 shared with other weapon families\n");
        compare(base,"rifle",report);
        compare(base,"burst",report);
        if(Files.mismatch(base.resolve("pistol-base.bin"),base.resolve("pistol-rail2.bin"))!=-1)
            throw new AssertionError("pistol changed");
        report.append("pistol frame 2375 identical\n");
        Files.writeString(base.resolve("metrics.txt"),report);
    }
}
