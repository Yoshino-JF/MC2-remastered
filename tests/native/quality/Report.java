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
        if(file.endsWith(".bin")){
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
    static void comparison(int[] base,int[] full)throws Exception{
        int[] out=new int[w*h];
        int[][] boxes=stem.equals("oil")?new int[][]{{650,0},{935,176}}:new int[][]{{220,336},{920,10}};
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            int[] box=boxes[y<h/2?0:1];
            int sx=box[0]*w/1280+(x<w/2?x:x-w/2)/2;
            int sy=box[1]*h/720+(y<h/2?y:y-h/2)/2;
            out[y*w+x]=(x<w/2?base:full)[sy*w+sx];
        }
        save("pair",out);
    }
    static String depthCheck(int[] mask,int[] fm)throws Exception{
        int[] depth=pixels("-depth.rgba"),filteredDepth=pixels("-filter-depth.rgba");
        BitSet distinct=new BitSet(1<<24);
        int protectedCount=0,world=0,far=0,changedDepth=0;
        for(int i=0;i<depth.length;i++){
            distinct.set(depth[i]);
            if(depth[i]!=filteredDepth[i])changedDepth++;
            if(mask[i]!=0)protectedCount++;
            double z=depth[i]/16777215.;
            if(z>=.1&&z<.8)world++;
            if(z>=.8&&z<.97)far++;
            for(int pass=0;pass<2;pass++){
                double d=pass==0?z:filteredDepth[i]/16777215.;
                int m=pass==0?mask[i]:fm[i];
                if(Math.min(Math.abs(d-.1),Math.abs(d-.97))>2./16777215. &&
                    ((d<.1||d>=.97)!=((m&0xff00)!=0)))throw new AssertionError("depth classification "+i);
            }
        }
        // The indoor prison wall fully occludes the far pass. Its draws must
        // exist, but they need not leave visible depth samples.
        if(distinct.cardinality()<32||world==0||protectedCount==0||changedDepth!=0)
            throw new AssertionError("missing depth or protection "+stem);
        return String.format(Locale.ROOT,"%s D24_unique=%d world=%d far=%d protected=%d AF_depth_changes=%d%n",
            stem,distinct.cardinality(),world,far,protectedCount,changedDepth);
    }
    static String test(String name)throws Exception{
        stem=name;
        int[] base=pixels(".bin");
        save("original",base);
        if(!Arrays.equals(base,pixels("-control.bin")))throw new AssertionError("baseline mismatch");
        if(!Files.exists(root.resolve(name+"-aa.rgba"))){
            if(!Files.readString(root.resolve(name+".log")).contains("POST bypass")||
               Files.exists(root.resolve(name+"-filter.bin")))throw new AssertionError("bad fallback");
            return name+" bypass, control identical\n";
        }
        int[] aa=pixels("-aa.rgba"),mask=pixels("-mask.rgba"),af=pixels("-filter.bin"),
              full=pixels("-filter-aa.rgba"),fm=pixels("-filter-mask.rgba");
        if(!Arrays.equals(base,pixels("-pass.rgba"))||!Arrays.equals(af,pixels("-filter-pass.rgba")))
            throw new AssertionError("pass mismatch");
        int smooth=0,filtered=0,both=0,overlay=0,leak=0;
        int[] map=new int[base.length];
        for(int i=0;i<base.length;i++){
            if(mask[i]!=0&&base[i]!=aa[i]||fm[i]!=0&&af[i]!=full[i])
                throw new AssertionError("AA changed a protected pixel at "+i);
            if((mask[i]&0xff0000)!=0)overlay++;
            if(base[i]!=aa[i])smooth++;
            if(base[i]!=af[i])filtered++;
            if(mask[i]!=0&&base[i]!=full[i])leak++;
            if(base[i]!=full[i])both++;
            map[i]=(base[i]!=af[i]?0x14ac99:0)|(af[i]!=full[i]?0xf58228:0);
        }
        if(smooth==0||filtered==0||overlay==0)throw new AssertionError("empty test");
        comparison(base,full);
        save("aa",aa);save("af",af);save("combined",full);save("map",map);
        String detail=Files.exists(root.resolve(name+"-depth.rgba"))?depthCheck(mask,fm):"";
        return String.format(Locale.ROOT,"%s %dx%d AA=%d AF=%d combined=%d AA_protected_changes=0 overlay=%d AF_under_protection=%d%n",
            name,w,h,smooth,filtered,both,overlay,leak)+detail;
    }
    public static void main(String[] args)throws Exception{
        root=Path.of(args[0]);w=Integer.parseInt(args[1]);h=Integer.parseInt(args[2]);
        if(args[3].equals("--cache")){
            for(int n=4;n<args.length;n++){
                stem=args[n];
                int[] base=pixels("-control.bin"), enhanced=pixels("-cold.bin");
                int changed=0,visible=0;
                for(int i=0;i<base.length;i++){
                    if(base[i]==enhanced[i])continue;
                    changed++;
                    for(int s=0;s<=16;s+=8){
                        if(Math.abs(((base[i]>>s)&255)-((enhanced[i]>>s)&255))>=8){
                            visible++;break;
                        }
                    }
                }
                System.out.printf("%s RGB_changed=%d max_channel_delta_ge_8=%d pixels=%d%n",stem,changed,visible,base.length);
                if(stem.equals("menu")!=(changed==0))throw new AssertionError("unexpected change "+stem);
                save("original",base);save("enhanced",enhanced);
            }
            return;
        }
        if(args[3].equals("--mobile")){
            for(String name:List.of("oil","prison")){
                stem=name;
                save("mobile",pixels("-aa.rgba"));
            }
            return;
        }
        StringBuilder report=new StringBuilder();
        for(int i=3;i<args.length;i++)report.append(test(args[i]));
        System.out.print(report);
        Files.writeString(root.resolve("metrics.txt"),report.toString());
    }
}
