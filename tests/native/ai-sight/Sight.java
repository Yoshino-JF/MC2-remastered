import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;
import javax.imageio.ImageIO;

class Sight {
    // Map the art onto the measured UV island, in original 1024-square texels.
    // The aperture and the control face have different horizontal spans.
    static double clamp(double x){return Math.min(1,Math.max(0,x));}
    static void bake(Path file,Path tile)throws Exception{
        bake(file,tile,4);
    }
    static void bake(Path file,Path tile,int scale)throws Exception{
        if(scale!=4 && scale!=6)throw new IllegalArgumentException("unsupported tile scale");
        var art=ImageIO.read(file.toFile());
        if(art==null || art.getWidth()!=1024 || art.getHeight()!=1536)throw new IOException("Expected 1024x1536 art");
        try(var out=new BufferedOutputStream(Files.newOutputStream(tile))){
            for(int y=0;y<83*scale;y++)for(int x=0;x<56*scale;x++){
                double u=1+(x+.5)/scale,v=640+(y+.5)/scale;
                double width=46+8*clamp((v-677)/7);
                double t=v<679?(.035+(v-645)*.415/34):(.45+(v-679)*.55/44);
                double s=.5+(u-28.5)/width;
                double[] channels=new double[3];
                for(int j=0;j<6;j++)for(int i=0;i<6;i++){
                    int sx=(int)(clamp(s+(i-2.5)/(6*scale*width))*1023+.5);
                    int sy=(int)(clamp(t+(j-2.5)/(6*scale*82))*1535+.5);
                    int pixel=art.getRGB(sx,sy);
                    for(int k=0;k<3;k++)channels[k]+=pixel>>(16-k*8)&255;
                }
                // Keep the measured scene lighting. The game brightens the diffuse layer.
                for(double sum:channels)out.write((int)Math.round(sum*.61/36));
            }
        }
    }
    public static void main(String[] args)throws Exception{
        bake(Path.of(args[0]),Path.of(args[1]));
        if(args.length==3)bake(Path.of(args[0]),Path.of(args[2]),6);
    }
}
