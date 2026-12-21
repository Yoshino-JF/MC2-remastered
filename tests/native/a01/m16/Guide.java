import java.awt.image.BufferedImage;
import java.nio.file.*;
import javax.imageio.ImageIO;
class Guide {
    public static void main(String[] args)throws Exception{
        var dir=Path.of(args[0]);
        var process=new ProcessBuilder("python","tests/native/a01/m16/prepare.py",args[0]).redirectError(ProcessBuilder.Redirect.INHERIT).start();
        byte[] data=process.getInputStream().readAllBytes();
        int size=1024*1024;
        if(process.waitFor()!=0||data.length!=4*size)throw new IllegalStateException("source decode");
        byte[] masks=Files.readAllBytes(dir.resolve("coverage.bin"));
        var sheet=new BufferedImage(512,512,BufferedImage.TYPE_INT_RGB);
        int total=0;
        for(int i=0;i<size;i++){
            if(masks[i]==0||masks[i+size]!=0)continue;
            int x=i%1024,y=i/1024;
            if(y<256&&x<512 || y>=512&&y<768&&x<256){
                sheet.setRGB(x,y<256?y:y-256,(data[4*i+2]&255)<<16 | (data[4*i+1]&255)<<8 | (data[4*i]&255));
                total++;
            }
        }
        // 35 extra low-detail edge texels fall outside this layout. Never touch them.
        if(total!=152443-202-35)throw new IllegalStateException("unexpected packing "+total);
        ImageIO.write(sheet,"png",dir.resolve("layout.png").toFile());
        System.out.println("M16 exclusive "+total);
    }
}
