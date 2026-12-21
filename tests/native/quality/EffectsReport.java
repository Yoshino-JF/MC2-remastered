import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

class EffectsReport extends SequenceReport {
    static String[] variants={"base","aa","lite","fx"};
    // Device-specific recommendation from both windows. A passing median
    // alone cannot compensate for a missed frame deadline in the tail.
    static final class Budget {
        final int fps;
        boolean full=true,lite=true;
        Budget(int fps){this.fps=fps;}
        boolean record(int variant,double extra,double p95){
            double ms=1000./fps;
            boolean ok=extra<=ms*.10 && p95<=ms;
            if(variant==1)full&=ok;
            if(variant==2)lite&=ok;
            return ok;
        }
        String choice(){return full?"full":lite?"lite":"off";}
    }
    static Budget[] budgets={new Budget(60),new Budget(30)};
    static void checkBudget(){
        Budget test=new Budget(60);
        require(test.record(1,1.5,16)&&test.record(2,1,14)&&test.choice().equals("full"),"full tier");
        require(!test.record(1,1.5,17)&&test.choice().equals("lite"),"tail fallback");
        require(!test.record(2,1.8,16)&&test.choice().equals("off"),"cost fallback");
        Budget lower=new Budget(30);
        require(lower.record(2,3.3,33.3)&&!lower.record(1,3.4,33.3)&&lower.choice().equals("lite"),"30Hz tier");
    }
    static void loadEffect(int m)throws Exception{
        String mode=variants[m],s=Files.readString(dir.resolve(mode+".log")).replace("\r","");
        Matcher pass=Pattern.compile("PASS GLES2 frames=4400 .*? programs=\\d+").matcher(s);
        require(pass.find()&&s.contains("SUMMARY mode="+(m==0?0:2)+" samples=650 "),"incomplete "+mode);
        if(m==0)reference=pass.group();
        require(reference.equals(pass.group()),"game events diverged "+mode);
        Matcher rows=Pattern.compile("(?m)^SEQ (\\d+) 0 ([01]) ([01]) (\\d+)$").matcher(s);
        int next=3751;
        while(rows.find()){
            int i=Integer.parseInt(rows.group(1));
            require(i==next++&&i<=4400,"frame number "+mode);
            var f=new Frame(i,0,Integer.parseInt(rows.group(2)),Integer.parseInt(rows.group(3)),Long.parseLong(rows.group(4)));
            require(f.ns()>0&&f.aa()==(m==0?0:f.world())&&(i<=4370||f.aa()==0),"composition "+mode);
            if(m>=2)require(f.aa()==data[1][i].aa(),"eligibility drift "+i);
            data[m][i]=f;
        }
        require(next==4401,"sample count "+mode);
    }
    static void timing(String label,int lo,int hi){
        double base=0;
        for(int m=0;m<variants.length;m++){
            int n=hi-lo+1;
            long[] times=new long[n];
            for(int i=lo;i<=hi;i++){
                require(m==0||data[m][i].aa()==1,"inactive in budget window "+i);
                times[i-lo]=data[m][i].ns();
            }
            Arrays.sort(times);
            double median=(times[(n-1)/2]+times[n/2])/2e6,p95=times[(95*n+99)/100-1]/1e6;
            if(m==0)base=median;
            log("%s %s n=%d median=%.3fms p95=%.3fms deltaMedian=%+.3fms",label,variants[m],n,median,p95,median-base);
            if(m==1||m==2)for(Budget budget:budgets){
                log("  AA %dHz %s",budget.fps,budget.record(m,median-base,p95)?"within":"over");
            }
        }
    }
    static void inspect(String tag,String name,byte[] src,byte[] mask,boolean neutral)throws Exception{
        byte[] a=read(tag);
        int changed=0,protectedCount=0,max=0;
        for(int i=0;i<a.length;i+=4){
            require(a[i+3]==src[i+3],"alpha");
            int diff=0;
            for(int c=0;c<3;c++)diff=Math.max(diff,Math.abs((a[i+c]&255)-(src[i+c]&255)));
            if(mask[i]!=0||mask[i+1]!=0){
                if(diff!=0)throw new AssertionError("protected "+tag+" at "+i/4);
                protectedCount++;
            }
            if(diff>0)changed++;
            max=Math.max(max,diff);
        }
        require(protectedCount>0,"missing mask "+tag);
        log("%s changed=%d maxChannel=%d protected=%d leaks=0",tag,changed,max,protectedCount);
        if(neutral)require(max<=1,"identity LUT "+max);
        else{
            require(changed>0,"empty "+tag);
            image(name,a);
        }
    }
    static void capture(int frame)throws Exception{
        byte[] src=read("base-"+frame);
        boolean enabled=data[1][frame].aa()!=0;
        require(enabled==(frame==3900||frame==4309||frame==4359),"unexpected eligibility "+frame);
        if(enabled)image("base-"+frame,src);
        byte[] mask=null;
        for(int m=1;m<variants.length;m++){
            String tag=variants[m]+"-"+frame;
            if(!enabled){
                require(Arrays.equals(src,read(tag)),"fallback "+tag);
                continue;
            }
            require(Arrays.equals(src,read(tag+"-source")),"input "+tag);
            byte[] actual=read(tag+"-mask");
            if(mask==null)mask=actual;
            require(Arrays.equals(mask,actual),"mask mismatch "+tag);
            inspect(tag,tag,src,mask,false);
        }
        if(!enabled){log("%d fallback identical",frame);return;}
        for(String[] pair:new String[][]{{"4","sharp"},{"8","lut"},{"16","bloom"},{"64","identity"}})
            inspect("fx-"+frame+"-"+pair[0],pair[1]+"-"+frame,src,mask,pair[0].equals("64"));
    }
    public static void main(String[] args)throws Exception{
        checkBudget();
        dir=Path.of(args[0]);
        for(int i=0;i<4;i++)loadEffect(i);
        timing("hold",3801,3959);timing("turn",4283,4370);
        for(int i:new int[]{3900,4020,4210,4260,4309,4359,4400})capture(i);
        for(Budget b:budgets)log("AA recommended %dHz=%s",b.fps,b.choice());
        Files.writeString(dir.resolve("effects.txt"),report.toString());
        System.out.println("PASS 4 replays, 2600 intervals, 3 active views, 4 bypass views, protected pixels and identity LUT");
    }
}
