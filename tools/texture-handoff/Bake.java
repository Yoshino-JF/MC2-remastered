import java.awt.image.BufferedImage;
import java.io.*;
import java.awt.RenderingHints;
import java.nio.file.*;
import javax.imageio.ImageIO;

// Offline importer for opaque, original, square tile artwork. Only for local QA.
class Bake {
    public static void main(String[] args)throws Exception{
        long start=System.nanoTime();
        var input=ImageIO.read(new File(args[0]));
        int n=Integer.parseInt(args[1]);
        if(input==null || input.getHeight()!=input.getWidth() || input.getColorModel().hasAlpha()
                || (n!=512 && n!=1024))throw new IOException("Expected square opaque RGB floor artwork");
        var texture=new BufferedImage(n,n,BufferedImage.TYPE_INT_RGB);
        var g=texture.createGraphics();
        try{
            g.setRenderingHint(RenderingHints.KEY_INTERPOLATION,RenderingHints.VALUE_INTERPOLATION_BICUBIC);
            g.drawImage(input,0,0,n,n,null);
        }finally{g.dispose();}
        byte[] rgba=new byte[n*n*4];
        for(int y=0;y<n;y++)for(int x=0;x<n;x++){
            int i=4*(y*n+x),v=texture.getRGB(x,y);
            rgba[i]=(byte)(v>>16);rgba[i+1]=(byte)(v>>8);rgba[i+2]=(byte)v;rgba[i+3]=(byte)255;
        }
        Files.write(Path.of(args[2]+".rgba"),rgba,StandardOpenOption.CREATE_NEW);
        try(var out=Files.newOutputStream(Path.of(args[2]+".png"),StandardOpenOption.CREATE_NEW)){
            if(!ImageIO.write(texture,"PNG",out))throw new IOException("PNG");
        }
        System.out.printf("Bake %d -> %d elapsed_ms=%.1f%n",input.getWidth(),n,(System.nanoTime()-start)/1e6);
    }
}
