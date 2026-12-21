package local.retrodroid.lab;

import java.util.Arrays;
import java.util.Locale;

// Android pointer IDs survive index changes. The guest only sees slots 0 and 1.
final class MenuInput {
    private final Finger[] fingers={new Finger(),new Finger()};
    // A third physical contact can take over the aiming slot for a weapon
    // gesture. The original game still receives only IDs 0 and 1.
    private Finger borrowed;
    private int parked=-1, parkedPoint;
    private boolean parkedRight;
    private boolean weaponGesture;
    private long weaponBox,stickBox;
    synchronized void controlBounds(long weapon,long stick){weaponBox=weapon;stickBox=stick;}
    private static boolean inside(long box,int point){
        int x=point>>>10,y=point&1023;
        return box!=0 && x>=(box&1023) && y>=((box>>>10)&1023) &&
               x<=((box>>>20)&1023) && y<=((box>>>30)&1023);
    }
    private int switches;
    synchronized void weaponGesture(boolean enabled){weaponGesture=enabled;}
    synchronized int weaponGestures(){return switches;}
    volatile boolean stopped;
    private boolean foreground,attached;
    private volatile boolean ready;

    // The UI thread never waits for the rendering thread. Both lifecycle
    // conditions must be true, in either callback order, before resuming.
    synchronized void foreground(boolean value){foreground=value;updateReady();}
    synchronized void attached(boolean value){attached=value;updateReady();}
    synchronized void stop(){stopped=true;updateReady();}
    boolean ready(){return ready;}
    private void updateReady(){
        ready=foreground && attached && !stopped;
        if(!ready)cancel();
        if(ready || stopped)notifyAll();
    }
    synchronized boolean awaitReady(){
        while(!ready && !stopped){
            try{wait();}
            catch(InterruptedException e){
                Thread.currentThread().interrupt();
                stop();
            }
        }
        return !stopped;
    }

    private static final class Finger {
        final int[] queue=new int[32];
        int id=-1,size,last,delivered;
        boolean right,movement;
        void push(int action,int point){
            if(action==2 && last==point)return;
            int packet=((action+1)<<20)|point;
            if(action==2 && size>0 && queue[size-1]>>>20==3){
                queue[size-1]=packet;
            }else{
                // Even under a move flood there must be space for UP.
                if(action==2 && size>=queue.length-1)return;
                queue[size++]=packet;
            }
            last=point;
            if(action==0)id=-1;
        }
        int poll(){
            if(size==0)return 0;
            int packet=queue[0];
            System.arraycopy(queue,1,queue,0,--size);
            delivered=(packet>>>20)==1?0:packet;
            return packet;
        }
        void cancel(){
            id=-1;size=0;
            // Drop gestures the guest hasn't seen. Release those it has.
            if(delivered!=0)push(0,delivered&0xfffff);
        }
    }
    synchronized void push(int id,int action,float x,float y,int w,int h){
        if(stopped || id<0 || action<0 || action>2)return;
        if(id==parked){
            if(action==0)parked=-1;
            else if(action==2 && w>0 && h>0)parkedPoint=point(x,y,w,h);
            return;
        }
        Finger target=null;
        for(Finger f:fingers)if(f.id==id)target=f;
        if(action==1){
            if(target!=null || w<=0 || h<=0)return;
            for(Finger f:fingers)if(f.id==-1){target=f;break;}
            if(target==null && borrowed==null && weaponGesture && x>=0 && y>=0 && x<w && y<h &&
                    (weaponBox!=0?inside(weaponBox,point(x,y,w,h)):x>=w*.75f && y<h*.12f)){
                // Never borrow the movement contact, even when it landed second.
                Finger a=fingers[0],b=fingers[1];
                // A drag across the centre line does not change thumb ownership.
                if(a.movement!=b.movement)target=a.movement?b:a;
                else if(!a.movement && a.right!=b.right)target=a.right?a:b;
                if(target==null || target.size>target.queue.length-5)return;
                parked=target.id;parkedPoint=target.last;parkedRight=target.right;
                target.push(0,parkedPoint);
                borrowed=target;
                switches++;
            }
            if(target==null || target.size>target.queue.length-2)return;
            target.id=id;
            target.right=x>=w*.5f;
            target.movement=inside(stickBox,point(x,y,w,h));
        }
        if(target==null)return;
        // Leave room for the third UP, restored DOWN and original UP.
        if(action==2 && target==borrowed && target.size>=target.queue.length-3)return;
        if(w<=0 || h<=0){
            if(action==0){target.push(0,target.last);restore(target);}
            return;
        }
        target.push(action,point(x,y,w,h));
        if(action==0)restore(target);
    }
    private static int point(float x,float y,int w,int h){
        int px=Math.max(0,Math.min(799,(int)(x*800/w)));
        int py=Math.max(0,Math.min(479,(int)(y*480/h)));
        return (px<<10)|py;
    }
    private void restore(Finger target){
        if(target!=borrowed)return;
        borrowed=null;
        if(parked>=0){
            target.id=parked;
            target.right=parkedRight;
            target.movement=false;
            target.push(1,parkedPoint);
        }
        parked=-1;
    }
    synchronized void cancel(){
        borrowed=null;parked=-1;
        for(Finger f:fingers)f.cancel();
    }
    synchronized void releaseOrphans(){
        if(borrowed!=null || parked>=0){cancel();return;}
        for(Finger f:fingers)if(f.id!=-1)f.cancel();
    }
    // Sample the lifecycle and both fingers under the same lock. A pause that
    // beats the render thread here must leave queued releases for the retry.
    synchronized long pollFrame(){
        if(stopped)return -1L;
        if(!ready)return -2L;
        return poll();
    }
    // One sample per finger per frame. Never collapse a short tap into one frame.
    synchronized long poll(){
        if(stopped)return 0;
        return fingers[0].poll()|((long)fingers[1].poll()<<32);
    }

    // Time one input callback through the next. Preserve the last pre-drop
    // window and first 60 steps after release, even if copied much later.
    static final class Phases {
        static final class Window {
            long total,park,work,swap;
            int n;
            void add(long elapsed,long waited,long active,long blocked){
                total+=elapsed;park+=waited;work+=active;swap+=blocked;n++;
            }
            String line(String name){
                if(n==0)return "";
                double scale=n*1e6;
                return String.format(Locale.ROOT,"\n%s n=%d ms=%.2f park=%.2f work=%.2f swap=%.2f",
                    name,n,total/scale,park/scale,work/scale,swap/scale);
            }
        }
        private Window recent=new Window(),previous=new Window(),before=new Window(),after=new Window();
        private long entered,start,park;
        private boolean pending,guard,collect;
        private int cap;
        void begin(long entry,long ready,long waited,int rate,boolean protectedStep){
            if(protectedStep && !guard){
                before=previous.n>0?previous:recent;
                after=new Window();collect=false;
            }
            if(guard && !protectedStep)collect=rate==90;
            if(rate!=90)collect=false;
            if(cap!=rate || guard!=protectedStep){recent=new Window();previous=new Window();}
            cap=rate;guard=protectedStep;
            entered=entry;start=ready;park=waited;pending=true;
        }
        void end(long now,long swap){
            if(!pending)return;
            pending=false;
            if(swap<0 || now-start<swap)return;
            long work=now-start-swap;
            recent.add(now-entered,park,work,swap);
            if(collect && after.n<60)after.add(now-entered,park,work,swap);
            if(recent.n==60){previous=recent;recent=new Window();}
        }
        String report(){
            return (previous.n==0?recent:previous).line("phase"+cap)+before.line("beforeB04")+after.line("afterB04");
        }
    }

    // Producer is the EGL thread. Only the logic thread mutates HUD counters.
    // One submitted tick plus its successor can return at most four views.
    static final class CompletedViews {
        private final long[][] ring=new long[8][6];
        private int head,count;
        synchronized void push(long begin,long ready,long due,long submit,long end,boolean mixed){
            if(count==ring.length)throw new IllegalStateException("view backlog");
            long[] v=ring[(head+count++)%ring.length];
            v[0]=begin;v[1]=ready;v[2]=due;v[3]=submit;v[4]=end;v[5]=mixed?1:0;
        }
        synchronized boolean poll(long[] out){
            if(count==0)return false;
            System.arraycopy(ring[head],0,out,0,6);
            head=(head+1)%ring.length;count--;
            return true;
        }
    }

    // Each view includes the work since input (or the preceding swap),
    // presentation wait and the call into EGL. Ignore incomplete pause pairs.
    static final class ViewTiming {
        private long start,ready,submit,work,wait,swap;
        private int n,late;
        private String line="viewMs sampling";
        void begin(long now){start=now;}
        void prepared(long now,long target){ready=now;if(now>target)late++;}
        void sending(long now){submit=now;}
        void sent(long now){
            work+=ready-start;
            wait+=submit-ready;
            swap+=now-submit;
            start=now;
            if(++n==90){
                line=String.format(Locale.ROOT,"viewMs n=90 work=%.2f wait=%.2f swap=%.2f readyLate=%d",
                    work/90e6,wait/90e6,swap/90e6,late);
                n=late=0;work=wait=swap=0;
            }
        }
        void reset(){n=late=0;work=wait=swap=0;line="viewMs sampling";}
        String report(){return line;}
    }

    // UI callback intervals are independent of EGL return times. Count short
    // and long gaps separately to reveal uneven delivery at a steady mean FPS.
    static final class TextureGaps {
        private long prior,peak;
        private int count,shortGaps,longGaps,stalls;
        private String line="texGap sampling";
        synchronized void reset(){
            prior=peak=0;count=shortGaps=longGaps=stalls=0;line="texGap sampling";
        }
        synchronized void add(long now){
            long dt=now-prior;
            boolean valid=prior!=0 && dt>0;
            prior=now;
            if(!valid)return;
            if(dt<10_000_000L)shortGaps++;
            if(dt>14_000_000L)longGaps++;
            if(dt>20_000_000L)stalls++;
            peak=Math.max(peak,dt);
            if(++count==90){
                line="texGap n=90 lt10="+shortGaps+" gt14="+longGaps+" gt20="+stalls+" maxUs="+peak/1000;
                count=shortGaps=longGaps=stalls=0;peak=0;
            }
        }
        synchronized String report(){return line;}
    }

    // Compare swaps and TextureView callbacks over the same elapsed time.
    // The UI thread is the only writer of updates. Only the renderer samples it.
    static final class Rates {
        private volatile int updates;
        private int startFrame, startUpdates, priorFrame, priorUpdates;
        private long startNs, priorNs;
        private boolean havePrior;
        private String readout="— FPS\n— ms", line="rates warming up";
        void textureUpdated(){updates++;}
        void reset(){
            startFrame=0;
            havePrior=false;
            readout="— FPS\n— ms";
            line="rates warming up";
        }
        boolean sample(int frame,long now){
            if(startFrame!=0 && now-startNs<500_000_000L)return false;
            int observed=updates;
            if(startFrame!=0){
                boolean both=havePrior && now-priorNs<=1_250_000_000L;
                long duration=now-(both?priorNs:startNs);
                int swaps=frame-(both?priorFrame:startFrame);
                int textures=observed-(both?priorUpdates:startUpdates);
                double fps=swaps*1e9/duration;
                readout=String.format(Locale.ROOT,"%.1f FPS\n%.1f ms",fps,duration/1e6/swaps);
                line=String.format(Locale.ROOT,
                    "rates end=%d spanMs=%.1f swapFPS=%.1f texFPS=%.1f swaps=%d updates=%d",
                    frame,duration/1e6,fps,textures*1e9/duration,swaps,textures);
                priorNs=startNs;
                priorFrame=startFrame;
                priorUpdates=startUpdates;
                havePrior=true;
            }
            startNs=now;
            startFrame=frame;
            startUpdates=observed;
            return true;
        }
        String hud(){return readout;}
        String report(){return line;}
    }

    // Durations between returned buffer swaps, including any intentional pacing.
    static final class Stats {
        private final long[] ns=new long[180];
        private long last,worst;
        private int worstFrame;
        private int count,pos;
        void resetWindow(){count=pos=0;}
        private boolean awaitingSwap;
        void resetAfterPause(){resetWindow();awaitingSwap=true;}
        int under10(){
            int n=0;
            for(int i=0;i<count;i++)if(ns[i]<10_000_000L)n++;
            return n;
        }
        void add(int frames,long now){
            // The resume callback can occur between swaps. Start the next
            // interval at the first returned swap, never at the callback.
            if(frames>1 && !awaitingSwap){
                ns[pos]=now-last;
                if(ns[pos]>worst){worst=ns[pos];worstFrame=frames;}
                pos=(pos+1)%ns.length;
                count=Math.min(count+1,ns.length);
            }
            awaitingSwap=false;
            last=now;
        }
        String details(){
            long max=0;
            int over50=0;
            for(int i=0;i<count;i++){
                max=Math.max(max,ns[i]);
                if(ns[i]>50_000_000L)over50++;
            }
            return String.format(Locale.ROOT,"windowMax=%.1fms over50ms=%d sessionMax=%.1fms@%d",
                max/1e6,over50,worst/1e6,worstFrame);
        }
        String summary(){
            if(count==0)return "warming up";
            long[] samples=Arrays.copyOf(ns,count);
            Arrays.sort(samples);
            long sum=0;
            for(long duration:samples)sum+=duration;
            return String.format(Locale.ROOT,"%.1f FPS · P95 %.1f ms · P99 %.1f ms · n=%d",
                count*1e9/Math.max(1,sum),samples[(count*95-1)/100]/1e6,
                samples[(count*99-1)/100]/1e6,count);
        }
    }
}
