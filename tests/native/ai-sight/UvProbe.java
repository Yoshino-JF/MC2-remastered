import java.io.*;
import java.nio.file.*;
import java.util.Locale;
import java.util.zip.CRC32;

// Diagnostic color charts for the 1024-square scoped weapon atlas.
// Reuse the same three 4K replays for any number of screen points.
class UvProbe {
    static final int W=3840,H=2160;
    static void chart(Path dir,String mode)throws IOException{
        byte[] pixels=new byte[2048*2048*4];
        int k=0;
        for(int y=0;y<2048;y++)for(int x=0;x<2048;x++){
            switch(mode){
                case "ref" -> {pixels[k++]=100;pixels[k++]=100;pixels[k++]=100;}
                case "coarse" -> {pixels[k++]=(byte)(x/64*14+8);pixels[k++]=(byte)(y/64*9+8);pixels[k++]=(byte)180;}
                case "uv" -> {pixels[k++]=(byte)(x%64*2+10);pixels[k++]=(byte)(y%64*2+10);pixels[k++]=(byte)(y/64*5+5);}
                default -> throw new AssertionError(mode);
            }
            pixels[k++]=(byte)255;
        }
        CRC32 crc=new CRC32();crc.update(pixels);
        try(var out=new DataOutputStream(Files.newOutputStream(dir.resolve(mode+".cache"),StandardOpenOption.CREATE_NEW))){
            out.writeBytes("RDTEX01");out.write(0);out.writeInt(2048);out.writeInt((int)crc.getValue());
            out.writeLong(0);out.write(pixels);
        }
    }
    static byte[] read(Path dir,String mode)throws IOException{
        byte[] p=Files.readAllBytes(dir.resolve(mode+".bin"));
        if(p.length!=W*H*4)throw new IOException("Not a 4K reference frame");
        return p;
    }
    static double ratio(byte[] sample,byte[] reference,int k){
        int a=sample[k]&255,b=reference[k]&255;
        if(a==255 || b<12 || b==255)return Double.NaN;
        return 100.*a/b;
    }
    public static void main(String[] args)throws IOException{
        Path dir=Path.of(args[0]);
        if(args.length==1){
            Files.createDirectories(dir);
            for(String key:new String[]{"ref","coarse","uv"})chart(dir,key);
            return;
        }
        byte[] ref=read(dir,"ref"),coarse=read(dir,"coarse"),uv=read(dir,"uv");
        for(int j=1;j<args.length;j++){
            String[] point=args[j].split(",");
            int x=Integer.parseInt(point[0]),y=Integer.parseInt(point[1]);
            if(x<0 || x>=W || y<0 || y>=H)throw new IllegalArgumentException(args[j]);
            int i=4*(y*W+x);
            double col=(ratio(coarse,ref,i+2)-8)/14,row=(ratio(uv,ref,i)-5)/5;
            double fx=(ratio(uv,ref,i+2)-10)/2,fy=(ratio(uv,ref,i+1)-10)/2;
            // Interpolation at a chart wrap, saturation or unmodified background is ambiguous.
            if(!(col>=-.15 && col<16 && row>=-.15 && row<24 && fx>=0 && fx<=63 && fy>=0 && fy<=63)
                || Math.abs(col-Math.rint(col))>.18 || Math.abs(row-Math.rint(row))>.22
                || ((coarse[i+2]==ref[i+2]) && (uv[i+1]==ref[i+1]) && (uv[i]==ref[i]))){
                System.out.println(args[j]+" skip");continue;
            }
            System.out.printf(Locale.ROOT,"%s -> %.2f,%.2f%n",args[j],Math.rint(col)*32+(fx+.5)/2,Math.rint(row)*32+(fy+.5)/2);
        }
    }
}
