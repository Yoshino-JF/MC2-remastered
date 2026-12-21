import javax.imageio.ImageIO;
import java.awt.image.BufferedImage;
import java.nio.file.*;
import java.util.Arrays;

class Preview {
    static final int W=1280,H=720;
    static int[] load(Path dir,String name)throws Exception{
        var bytes=Files.readAllBytes(dir.resolve(name+".rgba"));
        if(bytes.length!=W*H*4)throw new IllegalArgumentException("image size");
        int[] rgb=new int[W*H];
        for(int i=0;i<rgb.length;i++){
            if(bytes[4*i+3]!=-1)throw new AssertionError("alpha");
            rgb[i]=((bytes[4*i]&255)<<16)|((bytes[4*i+1]&255)<<8)|(bytes[4*i+2]&255);
        }
        var image=new BufferedImage(W,H,BufferedImage.TYPE_INT_RGB);
        image.setRGB(0,0,W,H,rgb,0,W);
        var file=dir.resolve(name+".png").toFile();
        if(!ImageIO.write(image,"png",file))throw new AssertionError("PNG");
        if(!Arrays.equals(image.getRGB(0,0,W,H,null,0,W),ImageIO.read(file).getRGB(0,0,W,H,null,0,W)))
            throw new AssertionError("PNG mismatch");
        return rgb;
    }
    public static void main(String[] args)throws Exception{
        var dir=Path.of(args[0]);
        int[] a=load(dir,"off"),b=load(dir,"on");
        int changed=0;
        for(int i=0;i<a.length;i++){
            if(a[i]!=b[i])changed++;
            for(int shift=0;shift<=16;shift+=8)if((b[i]>>shift&255)>(a[i]>>shift&255))
                throw new AssertionError("shadow brightened pixel");
        }
        if(changed<1000||changed>=a.length)throw new AssertionError("no contrast");
        System.out.printf("PASS device PNG roundtrip and shadow-only delta %d/%d%n",changed,a.length);
    }
}
