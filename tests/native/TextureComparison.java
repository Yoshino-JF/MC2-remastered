import java.awt.image.BufferedImage;
import java.nio.*;
import java.nio.file.*;
import java.util.*;
import javax.imageio.ImageIO;

// Desktop replay output is little-endian ARGB, top row first.
class TextureComparison {
    static final int W=3840,H=2160;
    static int luma(int p){return (77*(p>>16&255)+150*(p>>8&255)+29*(p&255)+128)>>8;}
    static int[] read(Path dir,String name)throws Exception{
        byte[] bytes=Files.readAllBytes(dir.resolve("rifle-"+name+".bin"));
        if(bytes.length!=4*W*H)throw new AssertionError("Expected 4K replay");
        int[] pixels=new int[W*H];
        ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().get(pixels);
        BufferedImage frame=new BufferedImage(W,H,BufferedImage.TYPE_INT_RGB);
        frame.setRGB(0,0,W,H,pixels,0,W);
        if(!ImageIO.write(frame,"png",dir.resolve(name+".png").toFile()))throw new AssertionError("PNG writer");
        return pixels;
    }
    public static void main(String[] args)throws Exception{
        Path dir=Path.of(args[0]);
        int[] base=read(dir,"base"),prev=base;
        var modes=List.of("base","cubic","sharp2","sharp4","edge2");
        BufferedImage samples=new BufferedImage(modes.size()*360,3*240,BufferedImage.TYPE_INT_RGB);
        int column=0;
        for(String name:modes){
            int[] current=name.equals("base")?base:read(dir,name);
            int row=0;
            for(int[] xy:new int[][]{{2160,1060},{2250,1410},{1540,1900}}){
                samples.setRGB(360*column,240*row++,360,240,current,xy[1]*W+xy[0],W);
            }
            column++;
            if(current==base)continue;
            int count=0,adjacent=0,over2=0,left=W,top=H,right=0,bottom=0;
            long delta=0;
            int[] hist=new int[256];
            for(int i=0;i<current.length;i++){
                if(prev[i]!=current[i]){
                    adjacent++;
                    if(Math.abs(luma(prev[i])-luma(current[i]))>2)over2++;
                }
                if(base[i]==current[i])continue;
                int x=i%W,y=i/W;
                left=Math.min(x,left);right=Math.max(x,right);
                top=Math.min(y,top);bottom=Math.max(y,bottom);
                count++;
                int diff=Math.abs(luma(base[i])-luma(current[i]));
                delta+=diff;hist[diff]++;
            }
            if(count==0 || adjacent==0)throw new AssertionError("No difference: "+name);
            if(left<1216 || top<1041 || right>3193)throw new AssertionError("Unexpected change outside measured foreground");
            int p95=0,n=hist[0];
            while(n<count*.95)n+=hist[++p95];
            System.out.printf(Locale.ROOT,"%s changed=%d bounds=%d,%d..%d,%d meanAbsY=%.3f p95Y=%d vsPrevious=%d prevAbsYAbove2=%d%n",
                name,count,left,top,right,bottom,(double)delta/count,p95,adjacent,over2);
            prev=current;
        }
        if(!ImageIO.write(samples,"png",dir.resolve("samples.png").toFile()))throw new AssertionError("PNG writer");
    }
}
