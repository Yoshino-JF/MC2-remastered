package local.retrodroid.lab;
import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;
import java.security.MessageDigest;
import java.util.zip.*;
import javax.imageio.ImageIO;

// Deterministic calibration patterns, no game files or extracted imagery.
public final class TextureTest {
    static int color(int x,int y,int side,boolean arms){
        if(x==0 && y==0)return 0x4066cc99;
        int u=x*1024/side,v=y*1024/side;
        boolean band=((u+v*2)/36)%4==0;
        int rgb=arms?(band?0x462511:0xff8628):(band?0x064256:0x14e2cf);
        if((u&127)<3 || (v&127)<3)rgb=arms?0xffdf98:0xc0ffff;
        if(((u>>7)+(v>>7))%3==0 && (x&7)<2)rgb=(rgb&0xfefefe)>>1;
        return 0xff000000|rgb;
    }
    static byte[] png(int side,boolean arms)throws IOException{
        BufferedImage img=new BufferedImage(side,side,BufferedImage.TYPE_INT_ARGB);
        int[] row=new int[side];
        for(int y=0;y<side;y++){
            for(int x=0;x<side;x++)row[x]=color(x,y,side,arms);
            img.setRGB(0,y,side,1,row,0,side);
        }
        ByteArrayOutputStream out=new ByteArrayOutputStream();
        ImageIO.write(img,"png",out);return out.toByteArray();
    }
    static byte[] zip(String name,byte[] png,byte[] arms)throws IOException{
        ByteArrayOutputStream data=new ByteArrayOutputStream();
        try(ZipOutputStream out=new ZipOutputStream(data)){
            out.putNextEntry(new ZipEntry(name));out.write(png);out.closeEntry();
            if(arms!=null){out.putNextEntry(new ZipEntry("arms.png"));out.write(arms);out.closeEntry();}
        }
        return data.toByteArray();
    }
    static String install(Path dir,byte[] zip)throws IOException{
        return TexturePack.install(dir,new ByteArrayInputStream(zip),(src,n,dst)->{
            BufferedImage img=ImageIO.read(src);
            if(img==null || img.getWidth()!=n || img.getHeight()!=n)throw new IOException();
            int[] row=new int[n];
            for(int y=0;y<n;y++){img.getRGB(0,y,n,1,row,0,n);dst.row(row);}
        });
    }
    static byte[] digest(Path path)throws Exception{
        MessageDigest d=MessageDigest.getInstance("SHA-256");
        try(InputStream in=Files.newInputStream(path)){
            byte[] b=new byte[65536];
            for(int n;(n=in.read(b))!=-1;)d.update(b,0,n);
        }
        return d.digest();
    }
    public static void main(String[] args)throws Exception{
        Path root=Files.createDirectories(Path.of(args[0]));
        byte[] arms=png(1024,true);
        for(int scale:new int[]{2,4}){
            Path dir=Files.createDirectories(root.resolve("pack"+scale));
            byte[] zip=zip("m16.png",png(1024*scale,false),arms);
            Files.write(root.resolve("MC2-Grid-"+scale+"x.zip"),zip);
            assert install(dir,zip).equals("M16 "+scale+"× · 手臂 2×");
            Path target=dir.resolve(TexturePack.FILE);
            try(RandomAccessFile cache=new RandomAccessFile(target.toFile(),"r")){
                cache.seek(24);assert cache.readInt()==0x66cc9940;
                cache.seek(24+4L*1024*1024*scale*scale);assert cache.readInt()==0x66cc9940;
            }
            System.out.println("PASS imported "+scale+"x M16 and 2x arms, straight alpha "+Files.size(target));
        }
        Path dir=Files.createDirectories(root.resolve("arms"));
        assert install(dir,zip("arms.png",arms,null)).equals("手臂 2×");
        Path target=dir.resolve(TexturePack.FILE);
        byte[] hash=digest(target);
        byte[] broken=arms.clone();broken[broken.length-15]^=1;
        for(byte[] invalid:new byte[][]{zip("../arms.png",arms,null),zip("m16.png",arms,null),
                zip("arms.png",broken,null),zip("gun.png",arms,null),new byte[]{1,2,3}}){
            try{install(dir,invalid);throw new AssertionError("accepted invalid input");}
            catch(IOException expected){}
            assert MessageDigest.isEqual(hash,digest(target));
        }
        assert install(dir,zip("arms.png",arms,null)).equals("手臂 2×");
        Path bad=root.resolve("corrupt.bin");
        Files.copy(target,bad,StandardCopyOption.REPLACE_EXISTING);
        try(RandomAccessFile f=new RandomAccessFile(bad.toFile(),"rw")){f.seek(128);f.writeInt(0x1234abcd);}
        System.out.println("PASS single atlas, bad name, path, size, CRC, corrupt archive and atomic replacement");
    }
}
