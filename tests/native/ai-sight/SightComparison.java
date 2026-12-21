import java.awt.image.BufferedImage;
import java.nio.*;
import java.nio.file.*;
import javax.imageio.ImageIO;

class SightComparison {
    static final int W=3840,H=2160;
    static int[] read(Path input)throws Exception{
        byte[] bytes=Files.readAllBytes(input);
        if(bytes.length!=W*H*4)throw new AssertionError("Expected 4K frame");
        int[] argb=new int[W*H];
        ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().get(argb);
        return argb;
    }
    static void save(BufferedImage image,Path path)throws Exception{
        if(!ImageIO.write(image,"png",path.toFile()))throw new AssertionError("PNG writer unavailable");
    }
    public static void main(String[] args)throws Exception{
        Path dir=Path.of(args[0]);
        boolean report=args.length==2 && args[1].equals("--report");
        int outside=0;
        for(String scene:new String[]{"rifle","burst"}){
            boolean idle=scene.equals("rifle");
            int[] control=read(dir.resolve(scene+"-sharp4.bin"));
            int[] ai=read(dir.resolve(scene+"-sight4.bin"));
            int[] bounds=idle?new int[]{2245,1094,2650,1652}:new int[]{2290,1124,2790,1802};
            int minX=W,minY=H,maxX=0,maxY=0,n=0,spill=0,peak=0;
            for(int i=0;i<ai.length;i++)if(ai[i]!=control[i]){
                if(i%W<bounds[0] || i/W<bounds[1] || i%W>bounds[2] || i/W>bounds[3]){
                    for(int shift=0;shift<32;shift+=8)
                        peak=Math.max(peak,Math.abs((ai[i]>>>shift&255)-(control[i]>>>shift&255)));
                    spill++;
                    continue;
                }
                minX=Math.min(i%W,minX);maxX=Math.max(i%W,maxX);
                minY=Math.min(i/W,minY);maxY=Math.max(i/W,maxY);n++;
            }
            System.out.printf("%s pixels=%d bounds=%d,%d..%d,%d%n",scene,n,minX,minY,maxX,maxY);
            // The burst frame has a closer camera and a full-screen color fringe.
            // Use separate measured envelopes and protect the clear aperture.
            System.out.printf("%s outside=%d peakDelta=%d%n",scene,spill,peak);
            outside+=spill;
            if(n<10000)throw new AssertionError("Unexpected sight position");
            for(int y=1190;y<1310;y++)for(int x=2390;x<2510;x++)
                if(ai[y*W+x]!=control[y*W+x])throw new AssertionError("Sight aperture changed");
            BufferedImage full=new BufferedImage(W,H,BufferedImage.TYPE_INT_RGB);
            full.setRGB(0,0,W,H,ai,0,W);
            save(full,dir.resolve(scene+"-ai.png"));
            int[][] columns=idle?new int[][]{read(dir.resolve("rifle-base.bin")),control,ai}:new int[][]{control,ai};
            int w=560,h=idle?700:780,x=Math.clamp((minX+maxX-w)/2,0,W-w),y=Math.clamp((minY+maxY-h)/2,0,H-h);
            BufferedImage strip=new BufferedImage(w*columns.length,h,BufferedImage.TYPE_INT_RGB);
            for(int j=0;j<columns.length;j++)strip.setRGB(w*j,0,w,h,columns[j],y*W+x,W);
            save(strip,dir.resolve(scene+"-comparison.png"));
        }
        if(outside>0){
            System.err.println("WARNING: changed pixels outside the sight: "+outside);
            if(!report)throw new AssertionError("Unexpected sight position");
        }
    }
}
