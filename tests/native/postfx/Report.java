import java.awt.image.BufferedImage;
import java.nio.*;
import java.nio.file.*;
import java.util.*;
import javax.imageio.ImageIO;

class Report {
    static int w,h;
    static Path root;
    static String stem;
    static int[] pixels(String file)throws Exception{
        byte[] bytes=Files.readAllBytes(root.resolve(stem+file));
        if(bytes.length!=w*h*4)throw new AssertionError("size "+file);
        int[] p=new int[w*h];
        if(file.equals(".bin")){
            ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().get(p);
            for(int i=0;i<p.length;i++)p[i]&=0xffffff;
        }else for(int j=0;j<h;j++)for(int i=0;i<w;i++){
            int index=((h-1-j)*w+i)*4;
            p[j*w+i]=((bytes[index]&255)<<16)|((bytes[index+1]&255)<<8)|(bytes[index+2]&255);
        }
        return p;
    }
    static void save(String tag,int[] rgb)throws Exception{
        var o=new BufferedImage(w,h,BufferedImage.TYPE_INT_RGB);
        o.setRGB(0,0,w,h,rgb,0,w);
        if(!ImageIO.write(o,"png",root.resolve(stem+"-"+tag+".png").toFile()))throw new AssertionError();
    }
    static String run(String name)throws Exception{
        stem=name;
        if(name.equals("menu")||name.equals("burst")){
            if(Files.exists(root.resolve(name+"-fx.rgba"))||!Files.readString(root.resolve(name+".log")).contains("POST bypass"))
                throw new AssertionError(name+" must bypass");
            save("original",pixels(".bin"));
            return name+" bypassed, no effect pass\n";
        }
        int[] base=pixels(".bin"),pass=pixels("-pass.rgba"),scene=pixels("-scene.rgba"),
            fx=pixels("-fx.rgba"),depth=pixels("-depth.rgba"),mask=pixels("-mask.rgba");
        if(!Arrays.equals(base,pass))throw new AssertionError("pass-through RGB");
        int[] counts=new int[4],changed=new int[4];
        int[] tone=pixels("-tone.rgba"),occlusion=pixels("-cavity.rgba"),opaque=pixels("-opaque.rgba");
        int ui=0,diff=0,max=0,late=0,cavity=0;
        long sum=0;
        BitSet unique=new BitSet(1<<24);
        var hist=new int[4][65536];
        for(int i=0;i<base.length;i++){
            int group=(mask[i]>>8&255)/85;
            boolean overlay=(mask[i]>>16)!=0;
            boolean transparent=(mask[i]&255)!=0;
            if(!transparent&&opaque[i]!=scene[i])throw new AssertionError("missed late draw");
            if(transparent)late++;
            if(transparent||overlay||group==0||group==3){
                if(tone[i]!=fx[i]||occlusion[i]!=0xffffff)throw new AssertionError("depth leak");
            }
            if(fx[i]!=tone[i])cavity++;
            if(!overlay&&base[i]!=scene[i])throw new AssertionError("missed overlay");
            if(overlay)ui++;
            counts[group]++;hist[group][depth[i]>>8]++;unique.set(depth[i]);
            if(base[i]!=fx[i]){
                if(overlay||group==0||group==3)throw new AssertionError("protected pixel "+i);
                diff++;changed[group]++;
                int d=0;
                for(int k=0;k<24;k+=8)d=Math.max(d,Math.abs((fx[i]>>k&255)-(base[i]>>k&255)));
                sum+=d;max=Math.max(max,d);
            }
        }
        if(unique.cardinality()<100||ui<1||(diff<100&&ui!=base.length))throw new AssertionError("empty test "+name);
        int[] tint={0xffad59,0x6be2ca,0x7fb5fc,0xbda6dd};
        for(int g=0;g<4;g++)for(int j=1;j<65536;j++)hist[g][j]+=hist[g][j-1];
        for(int i=0;i<base.length;i++){
            int g=(mask[i]>>8&255)/85;
            double k=1.-.76*hist[g][depth[i]>>8]/counts[g];
            int v=0;
            for(int j=0;j<24;j+=8)v|=((int)((tint[g]>>j&255)*k))<<j;
            depth[i]=v;
            mask[i]=(mask[i]>>16)!=0?0xff5661:(g==0||g==3)?0xe9ae57:(mask[i]&255)!=0?0x569dff:(base[i]&0xfcfcfc)>>2;
        }
        save("original",base);save("enhanced",fx);save("layers",depth);save("protected",mask);
        save("tone",tone);save("cavity",occlusion);
        return String.format(Locale.ROOT,"%s %dx%d passthroughRGB=identical depthValues=%d layers=%s overlay=%d late=%d changed=%d perLayer=%s cavity=%d protectedChanged=0 meanPeak=%.2f max=%d%n",
            name,w,h,unique.cardinality(),Arrays.toString(counts),ui,late,diff,Arrays.toString(changed),cavity,sum/(double)Math.max(1,diff),max);
    }
    public static void main(String[] args)throws Exception{
        root=Path.of(args[0]);w=Integer.parseInt(args[1]);h=Integer.parseInt(args[2]);
        StringBuilder report=new StringBuilder();
        for(int n=3;n<args.length;n++)report.append(run(args[n]));
        System.out.print(report);
        Files.writeString(root.resolve("metrics.txt"),report.toString());
    }
}
