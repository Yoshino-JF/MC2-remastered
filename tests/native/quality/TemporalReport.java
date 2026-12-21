import java.nio.file.*;
import java.util.*;
import java.util.regex.*;
import java.awt.image.BufferedImage;
import javax.imageio.ImageIO;

// Paired, matched-block diagnostics. Motion is estimated on the unmodified
// stream ONLY and then applied to every mode, including the original.
class TemporalReport {
    static final String[] names={"base","af2","af4","filter","aa","both"};
    static final int M=names.length,W=960,H=240,N=W*H,S=16;
    static final int[][] segments={{3880,3919},{3990,4032},{4283,4375}};
    static final int[] frames=new int[176];
    static final int[][] flags=new int[M][4401];
    static final long[][] clock=new long[M][4401];
    static final byte[][] y=new byte[M][];
    static Path root;
    static String reference;
    static StringBuilder report=new StringBuilder();
    static String[][] times=new String[2][M];
    static double[][] movement=new double[2][M];
    static void check(boolean ok,String why){if(!ok)throw new AssertionError(why);}
    static void log(String fmt,Object... a){report.append(String.format(Locale.ROOT,fmt,a)).append('\n');}
    static int u(byte[] b,int i){return b[i]&255;}
    static void load(int m)throws Exception{
        String name=names[m];
        String s=Files.readString(root.resolve(name+".log")).replace("\r","");
        int cap=m==1?2:m==2?4:8;
        check(s.contains("cap="+cap+".0 ")&&s.contains("STRIPS 176 960x240"),"cap or strips "+name);
        Matcher pass=Pattern.compile("PASS GLES2 frames=4400 .*? programs=\\d+").matcher(s);
        check(pass.find(),"runtime "+name);
        if(m==0)reference=pass.group();
        check(pass.group().equals(reference),"guest replay changed "+name);
        Matcher rows=Pattern.compile("(?m)^SEQ (\\d+) (\\d+) ([01]) ([01]) (\\d+)$").matcher(s);
        int next=3751,total=0;
        while(rows.find()){
            int i=Integer.parseInt(rows.group(1)),a=Integer.parseInt(rows.group(2)),
                scene=Integer.parseInt(rows.group(3)),aa=Integer.parseInt(rows.group(4));
            check(i==next++&&i<=4400,"sequence "+name);
            flags[m][i]=(a>0?1:0)+2*aa;
            total+=a;clock[m][i]=Long.parseLong(rows.group(5));
            check(clock[m][i]>0&&(flags[m][i]==0||scene==1&&i<=4370),"active during bypass "+name);
            if(m==2||m==3)check(flags[m][i]==flags[1][i],"AF eligibility "+name+" "+i);
        }
        check(next==4401&&s.contains(" applied="+total+" restored="+total+"\n"),"restore "+name);
        if(m==1||m==2||m==3||m==5)check(total>0&&s.contains(" af="+total+" tri=0"),"AF coverage "+name);
        y[m]=Files.readAllBytes(root.resolve(name+".gray"));
        check(y[m].length==frames.length*N,"strip size "+name);
        int on=0,off=0;
        for(int t=0;t<frames.length;t++){
            int f=frames[t];
            if(flags[m][f]==0){
                check(Arrays.equals(y[m],t*N,t*N+N,y[0],t*N,t*N+N),"bypass strip mismatch "+name+" "+f);
                off++;
            }else on++;
        }
        log("%s draws=%d samples=%d active=%d bypass_identical=%d",name,total,frames.length,on,off);
    }
    static void timings(String label,int lo,int hi){
        for(int m=0;m<M;m++){
            long[] d=Arrays.copyOfRange(clock[m],lo,hi+1);Arrays.sort(d);int n=d.length;
            int active=0;for(int i=lo;i<=hi;i++)if(flags[m][i]!=0)active++;
            double med=(d[(n-1)/2]+d[n/2])/2e6,p95=d[(95*n+99)/100-1]/1e6;
            log("%s %-6s frames=%d active=%d median_ms=%.3f p95_ms=%.3f",label,names[m],n,active,med,p95);
            if(label.equals("hold")||label.equals("turn"))
                times[label.equals("hold")?0:1][m]=String.format(Locale.ROOT,"%.2f / %.2f",med,p95);
        }
    }
    static int sad(byte[] b,int a,int c,int stride){
        int cost=0;
        for(int j=0;j<S;j+=stride)for(int i=0;i<S;i+=stride)
            cost+=Math.abs(u(b,a+j*W+i)-u(b,c+j*W+i));
        return cost;
    }
    static int match(int pos,int target){
        int bx=0,by=0,best=Integer.MAX_VALUE;
        for(int step:new int[]{4,1}){
            int x0=bx,y0=by,rx=step==4?40:3,ry=step==4?12:3;
            best=Integer.MAX_VALUE;
            for(int dy=y0-ry;dy<=y0+ry;dy+=step)for(int dx=x0-rx;dx<=x0+rx;dx+=step){
                int cost=sad(y[0],pos,target+dy*W+dx,2)*4+Math.abs(dx)+Math.abs(dy);
                if(cost<best){best=cost;bx=dx;by=dy;}
            }
        }
        return by*W+bx;
    }
    static void checkMatcher(){
        // A deterministic pattern with an exact 12, -4 translation. The
        // reverse check also guards against exchanging frame axes.
        y[0]=new byte[2*N];
        int a=110*W+431,b=a+N,shift=12-4*W;
        var random=new Random(3900);
        for(int j=0;j<S;j++)for(int i=0;i<S;i++)
            y[0][b+shift+j*W+i]=y[0][a+j*W+i]=(byte)random.nextInt(256);
        check(match(a,b)==shift&&match(b+shift,a+shift)==-shift,"motion sign");
        check(sad(y[0],a,b+shift,1)==0&&sad(y[0],a,b,1)>0,"motion alignment");
    }
    static class Stats {
        int blocks=0;
        BitSet pairs=new BitSet();
        long[] edge=new long[M],variation=new long[M],difference=new long[M];
        void add(int now,int prev){
            blocks++;
            pairs.set(now/N);
            for(int m=0;m<M;m++){
                var b=y[m];
                for(int j=0;j<S;j++)for(int i=0;i<S;i++){
                    int k=j*W+i,v=u(b,now+k),old=u(b,prev+k);
                    edge[m]+=Math.abs(v-u(b,now+k+1))+Math.abs(v-u(b,now+k+W));
                    variation[m]+=Math.abs(v-old);
                    difference[m]+=Math.abs((v-old)-(u(y[0],now+k)-u(y[0],prev+k)));
                }
            }
        }
        void print(String name){
            check(blocks>0,"no matched blocks "+name);
            double count=(double)blocks*S*S;
            for(int m=0;m<M;m++)log("%s %-6s blocks=%d pairs=%d spatial=%.4f aligned_change=%.4f enhancement_delta=%.4f",
                name,names[m],blocks,pairs.cardinality(),edge[m]/(2*count),variation[m]/count,difference[m]/count);
            if(name.equals("moving"))for(int m=0;m<M;m++){
                movement[0][m]=edge[m]/(2*count);
                movement[1][m]=variation[m]/count;
            }
        }
    }
    static void temporal(){
        Stats hold=new Stats(),moving=new Stats(),turn=new Stats(),switches=new Stats(),fire=new Stats();
        int transitions=0,pairs=0;
        for(int t=1;t<frames.length;t++){
            int f=frames[t];if(f!=frames[t-1]+1)continue;
            pairs++;
            boolean change=flags[1][f]!=flags[1][f-1]||flags[4][f]!=flags[4][f-1];
            if(change)transitions++;
            for(int row=32;row<=H-S-32;row+=24)for(int col=88;col<=W-S-88;col+=24){
                if((col>290&&col<610&&row<160)||(col>800&&row<96))continue;
                int now=t*N+row*W+col,previous=now-N;
                int low=255,high=0;
                for(int j=0;j<S;j+=2)for(int i=0;i<S;i+=2){
                    int v=u(y[0],now+j*W+i);low=Math.min(low,v);high=Math.max(high,v);
                }
                if(high-low<14)continue;
                int offset=match(now,previous),p=previous+offset;
                if(sad(y[0],now,p,1)>S*S*8)continue;
                int roundtrip=offset+match(p,now+offset);
                if(Math.abs(roundtrip)>W+1||Math.abs(roundtrip-Math.round((float)roundtrip/W)*W)>1)continue;
                if(change){switches.add(now,p);continue;}
                if(f<3960)hold.add(now,p);
                else if(f<4200)fire.add(now,p);
                else if(f<=4370){
                    turn.add(now,p);
                    int dy=Math.round((float)offset/W),dx=offset-dy*W;
                    if(dx*dx+dy*dy>=4)moving.add(now,p);
                }
            }
        }
        check(pairs==173&&transitions>0,"missing transitions");
        log("continuous_pairs=%d transitions=%d",pairs,transitions);
        hold.print("hold");fire.print("fire");turn.print("turn");moving.print("moving");switches.print("switch");
    }
    static void screens()throws Exception{
        for(int f:new int[]{3900,4020,4210,4260,4309,4359,4400}){
            byte[] original=Files.readAllBytes(root.resolve("base-"+f+".rgba"));
            for(int m=1;m<=2;m++){
                String stem=names[m]+"-"+f;
                byte[] a=Files.readAllBytes(root.resolve(stem+".rgba"));
                check(a.length==1280*720*4,"screen size "+stem);
                check(Arrays.equals(a,original)==(flags[m][f]==0),"full frame "+stem);
                BufferedImage im=new BufferedImage(1280,720,BufferedImage.TYPE_INT_RGB);
                for(int i=0;i<a.length;i+=4){
                    int x=(i/4)%1280,r=719-i/5120;
                    im.setRGB(x,r,(u(a,i)<<16)|(u(a,i+1)<<8)|u(a,i+2));
                }
                check(ImageIO.write(im,"png",root.resolve(stem+".png").toFile()),"png");
            }
        }
        for(int m=0;m<M;m++)for(int f:new int[]{3900,4020,4309,4359}){
            int index=Arrays.binarySearch(frames,f);check(index>=0,"frame missing");
            byte[] a=Files.readAllBytes(root.resolve(names[m]+"-"+f+".rgba"));
            for(int j=0;j<H;j++)for(int i=0;i<W;i++){
                int k=((719-j)*1280+i+160)*4;
                int l=(77*u(a,k)+150*u(a,k+1)+29*u(a,k+2)+128)>>8;
                if(l!=u(y[m],index*N+j*W+i))throw new AssertionError("strip orientation "+f);
            }
        }
    }
    public static void main(String[] args)throws Exception{
        root=Path.of(args[0]);int t=0;checkMatcher();
        for(int[] range:segments)for(int f=range[0];f<=range[1];f++)frames[t++]=f;
        for(int m=0;m<M;m++)load(m);
        timings("hold",3801,3959);timings("fire",3961,4140);
        timings("turn",4201,4370);timings("active",4283,4370);
        temporal();screens();
        Files.writeString(root.resolve("temporal.txt"),report);
        String[] titles={"原版","2× 过滤","4× 过滤","8× 过滤","仅抗锯齿","8× + 抗锯齿"};
        var html=new StringBuilder();
        for(int m=0;m<M;m++)html.append(String.format(Locale.ROOT,
            "<tr data-mode=\"%s\"><th>%s</th><td>%s</td><td>%s</td><td>%.2f</td><td>%.2f</td></tr>%n",
            names[m],titles[m],times[0][m],times[1][m],movement[0][m],movement[1][m]));
        Files.writeString(root.resolve("temporal-rows.html"),html);
        System.out.println("PASS 6 modes, 176 strips per mode, 173 adjacent pairs, motion and fallback checks");
    }
}
