package local.retrodroid.lab;

public final class MenuTest {
    static long pair(int first,int second){return first|((long)second<<32);}
    static int event(int action,int x,int y){return ((action+1)<<20)|(x<<10)|y;}
    static void thirdFinger(){
        for(boolean flipped:new boolean[]{false,true})for(int path=0;path<4;path++){
            MenuInput q=new MenuInput();
            q.foreground(true);q.attached(true);
            int a=flipped?1:0,b=1-a;
            q.push(a,1,a==0?140:500,250,800,480);
            q.push(b,1,b==0?140:500,250,800,480);
            q.poll();
            q.push(6,1,740,25,800,480);
            assert q.poll()==0; // off by default
            q.weaponGesture(true);
            q.push(6,1,740,125,800,480);
            assert q.poll()==0;
            q.push(6,1,740,25,800,480);
            int shift=flipped?0:32,other=32-shift;
            assert q.poll()==((long)event(0,500,250)<<shift);
            assert q.poll()==((long)event(1,740,25)<<shift);
            q.push(0,2,146,215,800,480);
            q.push(1,2,573,253,800,480);
            q.push(6,2,640,26,800,480);
            assert q.poll()==(((long)event(2,640,26)<<shift)|((long)event(2,146,215)<<other));
            if(path==1)q.push(1,0,573,253,800,480);
            if(path==2)q.cancel();
            q.push(6,0,640,26,800,480);
            long up=(long)event(0,640,26)<<shift;
            if(path==2)up|=(long)event(0,146,215)<<other;
            assert q.poll()==up;
            if(path==0 || path==3){
                if(path==3)q.push(1,0,573,253,800,480);
                assert q.poll()==((long)event(1,573,253)<<shift);
                if(path==3)assert q.poll()==((long)event(0,573,253)<<shift);
            }
            assert q.poll()==0 && q.weaponGestures()==1;
        }
        MenuInput q=new MenuInput();
        q.weaponGesture(true);
        q.push(0,1,140,300,800,480);q.push(1,1,510,210,800,480);q.poll();
        q.push(0,2,420,290,800,480);q.push(1,2,365,205,800,480);q.poll();
        q.push(5,1,740,25,800,480);
        assert q.poll()==pair(0,event(0,365,205));
        assert q.poll()==pair(0,event(1,740,25));
        q.releaseOrphans();
        assert q.poll()==pair(event(0,420,290),event(0,740,25));
        q.push(1,1,288,300,800,480);
        assert q.poll()==event(1,288,300) && q.poll()==0;
        // Both thumbs start in the right half. The joystick must keep its slot
        // even if it is on the right, and the new weapon anchor can be on the left.
        MenuInput moved=new MenuInput();
        moved.controlBounds(70L|(60L<<10)|(240L<<20)|(120L<<30),430L|(200L<<10)|(565L<<20)|(435L<<30));
        moved.weaponGesture(true);
        moved.push(1,1,500,300,800,480);moved.push(2,1,740,390,800,480);moved.poll();
        moved.push(3,1,720,25,800,480);assert moved.poll()==0;
        for(int cycle=0;cycle<2;cycle++){
            moved.push(4,1,165,92,800,480);
            assert moved.poll()==pair(0,event(0,740,390));
            assert moved.poll()==pair(0,event(1,165,92));
            moved.push(4,0,95,92,800,480);
            assert moved.poll()==pair(0,event(0,95,92));
            assert moved.poll()==pair(0,event(1,740,390));
        }
        assert moved.weaponGestures()==2;
        System.out.println("PASS third-contact routing, custom weapon and stick positions, crossed thumbs, orphan cleanup, flipped fingers, early release, cancellation and restoration");
    }
    static void handoff(){
        // UI changes state after the last optimistic ready check, but before
        // the render thread acquires the input lock. No timing assumptions.
        for(int kind=0;kind<3;kind++){
            MenuInput q=new MenuInput();
            q.foreground(true);q.attached(true);
            q.push(8,1,31,71,800,480);q.push(9,1,710,426,800,480);
            assert q.poll()==pair(event(1,31,71),event(1,710,426));
            assert q.ready();
            if(kind==0)q.foreground(false);
            else if(kind==1)q.attached(false);
            else q.stop();
            long outcome=q.pollFrame();
            assert outcome==(kind==2?-1L:-2L):"late transition consumed a frame: "+outcome;
            q.foreground(true);q.attached(true);
            if(kind==2){assert !q.ready() && q.pollFrame()==-1L;continue;}
            assert q.pollFrame()==pair(event(0,31,71),event(0,710,426));
            assert q.pollFrame()==0;
        }
        System.out.println("PASS late pause, detach and exit at frame handoff");
    }
    static void lifecycle() throws Exception {
        assert RenderMode.DIRECT_FPS==60 && RenderMode.intervalNs(RenderMode.DIRECT_FPS)==16_666_667L;
        for(int[] s:new int[][]{{2436,1120,2436,1120},{1920,1080,1920,1080},
                {1286,960,1286,723},{2048,1536,2048,1152},{2400,1080,2400,1080},
                {2340,1080,2340,1080},{2520,1080,2400,1080},{3840,2160,3840,2160}}){
            int w=RenderMode.viewportWidth(s[0],s[1]),h=RenderMode.viewportHeight(s[0],s[1]);
            RenderMode m=RenderMode.direct(w,h);
            assert m.width==s[2] && m.height==s[3] && m.width==w && m.height==h;
            MenuInput touches=new MenuInput();
            touches.push(1,1,w/2f,h/2f,w,h);touches.push(1,0,w,h,w,h);
            assert touches.poll()==event(1,400,240) && touches.poll()==event(0,799,479);
            touches.push(1,1,0,0,w,h);touches.push(2,1,w-1,h-1,w,h);
            assert touches.poll()==pair(event(1,0,0),event(1,799,479));
            assert m.fitWidth(s[0],s[1])==w && m.fitHeight(s[0],s[1])==h;
        }
        assert RenderMode.direct(0,0).width==1280 && RenderMode.direct(9000,5000).height==720;
        System.out.println("PASS adaptive 16:9 to 20:9 viewport, both touch edges, reattachment and direct 60 Hz");
        MenuInput q=new MenuInput();
        assert !q.ready();
        q.attached(true);
        assert !q.ready();
        q.foreground(true);
        assert q.ready();
        q.push(1,1,25,20,800,480);
        q.push(2,1,60,90,800,480);
        assert q.poll()==pair(event(1,25,20),event(1,60,90));
        q.push(1,2,35,30,800,480);
        q.foreground(false);
        q.attached(false);
        assert !q.ready() && !q.stopped;
        q.foreground(true);
        assert !q.ready();
        java.util.concurrent.FutureTask<Boolean> wake=new java.util.concurrent.FutureTask<>(q::awaitReady);
        Thread worker=new Thread(wake);
        worker.setDaemon(true);worker.start();
        q.attached(true);
        assert wake.get(2,java.util.concurrent.TimeUnit.SECONDS);
        assert q.poll()==pair(event(0,25,20),event(0,60,90));
        assert q.poll()==0;
        for(int i=0;i<100;i++){
            q.foreground(false);
            if(i%2==0){q.attached(false);q.attached(true);}
            assert !q.ready();
            q.foreground(true);
            assert q.ready() && !q.stopped;
        }
        q.foreground(false);
        java.util.concurrent.FutureTask<Boolean> exit=new java.util.concurrent.FutureTask<>(q::awaitReady);
        worker=new Thread(exit);worker.setDaemon(true);worker.start();
        q.stop();
        assert !exit.get(2,java.util.concurrent.TimeUnit.SECONDS);
        q.foreground(true);q.attached(true);
        assert !q.ready() && !q.awaitReady();
        MenuInput.Stats s=new MenuInput.Stats();
        s.add(1,0);s.add(2,12_000_000L);
        s.resetAfterPause();
        assert s.summary().equals("warming up");
        // A partial interval after resume can be just 2.3 ms on M610BB.
        s.add(3,60_002_300_000L);
        assert s.summary().equals("warming up") && s.under10()==0;
        s.add(4,60_013_300_000L);
        assert s.summary().equals("90.9 FPS · P95 11.0 ms · P99 11.0 ms · n=1");
        assert s.details().equals("windowMax=11.0ms over50ms=0 sessionMax=12.0ms@2");
        System.out.println("PASS lifecycle gates, repeated resume, two-finger release, exit while paused, FPS reset");
    }
    public static void main(String[] args) throws Exception {
        thirdFinger();
        handoff();
        lifecycle();
        assert RenderMode.hudDip(0)==10 && RenderMode.hudDip(1)==8 && RenderMode.hudDip(2)==13;
        assert RenderMode.hudDip(-1)==10 && RenderMode.hudDip(50)==10;
        for(int[] size:new int[][]{{2436,1120},{2048,1536},{2520,1080},{1280,720},{3840,2160}}){
            int w=size[0],h=size[1],vw=RenderMode.viewportWidth(w,h),vh=RenderMode.viewportHeight(w,h);
            for(int left:new int[]{0,74})for(int right:new int[]{0,90})for(int scale=0;scale<3;scale++){
                int rw=RenderMode.hudDip(scale)*14,rh=RenderMode.hudDip(scale)*6;
                for(int a=0;a<=6;a++){
                    int[] pos=RenderMode.hudPlacement(w,h,vw,vh,rw,rh,10,left,20,right,32,a);
                    assert pos[0]>=left+10 && pos[0]+rw<=w-right-10;
                    assert pos[1]>=30 && pos[1]+rh<=h-42;
                    if(a!=0)assert pos[1]==(a<=3?30:h-42-rh);
                    if(a==1 || a==4)assert pos[0]==left+10;
                    if(a==3 || a==6)assert pos[0]+rw==w-right-10;
                    if(a==2 || a==5)assert pos[0]==(w+left-right-rw)/2;
                    if(a==0)assert java.util.Arrays.equals(pos,RenderMode.hudPosition(w,h,vw,vh,rw,rh,10,left,20,right));
                }
            }
        }
        assert RenderMode.hudAnchor(7)==0 && RenderMode.hudAnchor(-1)==0;
        System.out.println("PASS 420 HUD placements, original auto layout, cutouts, font sizes and reset");
        MenuInput.TextureGaps gaps=new MenuInput.TextureGaps();
        long clockNs=1L;
        gaps.add(clockNs);
        for(int i=0;i<90;i++)gaps.add(clockNs+=i%3==2?16_666_667L:8_333_333L);
        assert gaps.report().equals("texGap n=90 lt10=60 gt14=30 gt20=0 maxUs=16666");
        gaps.reset();
        assert gaps.report().equals("texGap sampling");
        for(int i=0;i<=90;i++)gaps.add(clockNs+=11_111_111L);
        assert gaps.report().equals("texGap n=90 lt10=0 gt14=0 gt20=0 maxUs=11111");
        System.out.println("PASS uneven and uniform 90 Hz TextureView callback intervals");
        long fixedStep=RenderMode.intervalNs(60);
        RenderMode.Presentation pacer=new RenderMode.Presentation();
        long deadline=fixedStep;
        for(int tick=0;tick<300;tick++,deadline+=fixedStep){
            long margin=pacer.begin(deadline);
            assert margin==Math.max(RenderMode.Presentation.MIN,RenderMode.Presentation.MAX-250_000L*(tick/30));
            long due=deadline+margin-((tick&1)==0?5_555_556L:11_111_111L);
            pacer.swapped(due-3_000_000L,due,due+50_000L,due+600_000L,true,(tick&1)==0?5_555_556:11_111_111);
            assert pacer.marginUs()==margin/1000;
            if((tick&1)!=0)pacer.swapped(due+5_000_000L,due+11_111_111L,due+11_111_111L,due+12_111_111L,false,0);
        }
        // The loop has already advanced deadline to the next simulation step.
        assert pacer.begin(deadline)==RenderMode.Presentation.MIN;
        for(int i=0;i<4;i++){
            pacer.swapped(deadline+1000,deadline,deadline+1500,deadline+2500,true,5_555_556);
            deadline+=fixedStep;
            assert pacer.begin(deadline)==RenderMode.Presentation.MIN+(i+1)*500_000L;
        }
        for(int i=0;i<31;i++){
            pacer.swapped(deadline-4_000_000L,deadline,deadline,deadline+100_000L,true,5_555_556);
            deadline+=fixedStep;
            pacer.begin(deadline);
        }
        assert pacer.marginUs()==2527;
        assert pacer.begin(deadline+100_000_000L)==RenderMode.Presentation.MAX;
        System.out.println("PASS bounded adaptive margin, paired views, stalls and resume");
        // Deterministic 3:2 workload, not a measurement from a phone.
        deadline+=200_000_000L;
        int missed=0;
        for(int tick=0;tick<120;tick++,deadline+=fixedStep){
            long margin=pacer.begin(deadline);
            int lead=(tick&1)==0?5_555_556:11_111_111;
            long ready=deadline-fixedStep+8_067_000L+1_810_000L;
            long due=deadline+margin-lead,submit=Math.max(ready,due);
            if(ready>due)missed++;
            pacer.swapped(ready,due,submit,submit+760_000L,true,lead);
            if((tick&1)!=0){
                long second=deadline+margin;
                pacer.swapped(submit+2_570_000L,second,second,second+760_000L,false,0);
            }
        }
        assert missed==8 && pacer.marginUs()==4777;
        assert pacer.report().equals("earlySlot n=30 late=0 peakUs=0");
        for(int i=0;i<30;i++,deadline+=fixedStep){
            assert pacer.begin(deadline)<=RenderMode.Presentation.LIMIT;
            pacer.swapped(deadline,deadline-2_000_000L,deadline,deadline+600_000L,true,11_111_111);
        }
        assert pacer.marginUs()==RenderMode.Presentation.LIMIT/1000;
        assert pacer.begin(deadline+60_000_000L)==RenderMode.Presentation.MAX;
        assert pacer.report().equals("earlySlot sampling");
        System.out.println("PASS 60/90 heavy-slot model: 8 misses in 60 early slots, last 30 on time");
        // M610BB 0.6.16: use the reported window means as a deterministic
        // load, not a trace of the phone's actual frame times.
        deadline+=200_000_000L;
        missed=0;
        long lastSubmit=0,largestGap=0,smallestGap=Long.MAX_VALUE;
        for(int tick=0;tick<120;tick++,deadline+=fixedStep){
            long margin=pacer.begin(deadline);
            int lead=(tick&1)==0?5_555_556:11_111_111;
            long ready=deadline-fixedStep+13_401_000L+137_000L+900_000L;
            long due=deadline+margin-lead,submit=Math.max(ready,due);
            if(tick>=60){
                if(ready>due)missed++;
                largestGap=Math.max(largestGap,submit-lastSubmit);
                smallestGap=Math.min(smallestGap,submit-lastSubmit);
            }
            pacer.swapped(ready,due,submit,submit+700_000L,true,lead);
            lastSubmit=submit;
            if((tick&1)!=0){
                long second=deadline+margin;
                if(tick>=60){
                    largestGap=Math.max(largestGap,second-submit);
                    smallestGap=Math.min(smallestGap,second-submit);
                }
                pacer.swapped(submit+1_600_000L,second,second,second+700_000L,false,0);
                lastSubmit=second;
            }
        }
        System.out.println("M610BB model late="+missed+"/30 gapNs="+smallestGap+".."+largestGap);
        assert missed==0 && smallestGap>=10_800_000L && largestGap<=11_600_000L;
        assert pacer.begin(deadline+100_000_000L)==RenderMode.Presentation.MAX;
        assert RenderMode.fixedDeadline(0,0)==fixedStep;
        assert RenderMode.fixedDeadline(fixedStep,fixedStep+3_000_000)==2*fixedStep;
        assert RenderMode.fixedDeadline(fixedStep,4*fixedStep)==5*fixedStep;
        MenuInput.Phases timing=new MenuInput.Phases();
        long t=0;
        for(int i=0;i<60+68+866;i++){
            boolean protection=i>=60 && i<128;
            long wait=protection?9_000_000L:3_000_000L;
            long block=i>=128 && i<188?8_000_000L:2_000_000L;
            timing.begin(t,t+wait,wait,protection?60:90,protection);
            t+=wait+6_000_000L+block;
            timing.end(t,block);
        }
        String segments=timing.report();
        assert segments.contains("beforeB04 n=60 ms=11.00 park=3.00 work=6.00 swap=2.00");
        assert segments.contains("afterB04 n=60 ms=17.00 park=3.00 work=6.00 swap=8.00");
        assert segments.contains("phase90 n=60 ms=11.00");
        timing.begin(t,t,0,90,false);
        timing.end(t+9_000_000_000L,-1);
        assert timing.report().equals(segments);
        MenuInput.ViewTiming viewTiming=new MenuInput.ViewTiming();
        for(int i=0;i<90;i++){
            long start=i*12_000_000L;
            if(i%3!=2)viewTiming.begin(start);
            viewTiming.prepared(start+7_000_000L,start+(i<4?6_000_000L:10_000_000L));
            viewTiming.sending(start+10_000_000L);
            viewTiming.sent(start+12_000_000L);
        }
        assert viewTiming.report().equals("viewMs n=90 work=7.00 wait=3.00 swap=2.00 readyLate=4");
        viewTiming.reset();
        assert viewTiming.report().equals("viewMs sampling");
        MenuInput.CompletedViews receipts=new MenuInput.CompletedViews();
        long[] receipt=new long[6];
        for(int batch=0;batch<32;batch++){
            int id=batch;
            Thread submit=new Thread(()->{
                for(int j=0;j<4;j++)receipts.push(id,j,4,5,6,j%2==0);
            });
            submit.start();
            submit.join();
            for(int j=0;j<4;j++){
                assert receipts.poll(receipt);
                assert receipt[0]==batch && receipt[1]==j && receipt[5]==1-j%2;
            }
            assert !receipts.poll(receipt);
        }
        MenuInput q=new MenuInput();
        int[] pillar=RenderMode.hudPosition(2436,1120,1991,1120,140,70,10,0,0,0);
        assert pillar[0]+140<=222 && pillar[1]>=10;
        int[] cutout=RenderMode.hudPosition(2436,1120,1991,1120,140,70,10,100,0,0);
        assert cutout[0]>=2214 && cutout[0]+140<=2436;
        int[] full=RenderMode.hudPosition(2436,1120,2436,1120,140,70,10,72,16,0);
        assert full[0]==487 && full[1]>=26;
        int[] letter=RenderMode.hudPosition(1920,1200,1920,960,111,70,10,0,0,0);
        assert letter[1]+70<=120;
        assert RenderMode.intervalNs(60)==16666667L;
        assert RenderMode.intervalNs(30)==33333334L;
        assert RenderMode.sessionRate(90,false)==90;
        assert RenderMode.sessionRate(90,true)==60;
        assert RenderMode.sessionRate(60,true)==60;
        assert RenderMode.sessionRate(30,true)==30;
        assert RenderMode.sessionRate(30,false)==30;
        assert RenderMode.fps(30)==60; // temporary setting is not a launcher preset
        assert RenderMode.intervalNs(90)==11111112L;
        assert RenderMode.intervalNs(120)==RenderMode.intervalNs(90);
        for(int requested:new int[]{60,90,120,144,0}){
            long step=RenderMode.intervalNs(requested),due=0;
            for(long delay:new long[]{0,100,9000000,16000000,80000000,0}){
                long now=due+delay;
                due=RenderMode.nextDeadline(due,now,step);
                assert due-now>=11111112L && due-now<=step;
            }
        }
        assert RenderMode.fps(0)==60 && RenderMode.fps(999)==60;
        float[] modes={60,119.88f,144};
        assert RenderMode.refreshHint(90,33,modes)==119.88f;
        assert RenderMode.refreshHint(90,34,modes)==90;
        assert RenderMode.refreshHint(120,33,new float[]{60,90})==90;
        assert RenderMode.refreshHint(120,37,modes)==90;
        assert RenderMode.refreshHint(120,33,modes)==119.88f;
        for(int[] preset:new int[][]{{1,800,480},{2,1600,960},{0,2436,1120},{1080,1920,1080},{2160,3840,2160}}){
            RenderMode mode=RenderMode.choose(preset[0],1120,2436);
            assert mode.width==preset[1] && mode.height==preset[2];
            int w=mode.fitWidth(2310,964),h=mode.fitHeight(2310,964);
            assert w<=2310 && h<=964 && Math.abs(w-mode.width*(double)h/mode.height)<=1.1;
            q.push(7,1,w/2f,h/2f,w,h);q.push(7,0,w,h,w,h);
            assert q.poll()==event(1,400,240) && q.poll()==event(0,799,479);
        }
        assert RenderMode.choose(0,3840,2160).width==3840;
        assert RenderMode.choose(0,0,0).width==1600;
        assert RenderMode.choose(0,10000,8000).height==960;
        q.push(31,1,280,680,1600,960);
        q.push(32,1,1450,790,1600,960);
        assert q.poll()==pair(event(1,140,340),event(1,725,395));
        q.push(32,0,1450,790,1600,960);
        q.push(31,0,280,680,1600,960);
        assert q.poll()==pair(event(0,140,340),event(0,725,395));
        q.push(8,2,10,10,80,48);
        q.push(8,1,40,24,80,48);
        q.push(8,2,0,0,80,48);
        q.push(8,2,160,160,80,48);
        q.push(8,0,-1,-1,80,48);
        assert q.poll()==((2<<20)|(400<<10)|240);
        assert q.poll()==((3<<20)|(799<<10)|479);
        assert q.poll()==1<<20;
        assert q.poll()==0;
        for(int i=0;i<50;i++){
            q.push(5,1,0,0,1,1);
            q.push(5,0,0,0,1,1);
        }
        for(int i=0;i<16;i++){
            assert q.poll()==2<<20;
            assert q.poll()==1<<20;
        }
        assert q.poll()==0;
        // Arbitrary IDs, reverse index order, simultaneous moves, third pointer ignored.
        q.push(23,1,140,340,800,480);
        q.push(3,1,610,210,800,480);
        q.push(11,1,50,40,800,480);
        assert q.poll()==pair(event(1,140,340),event(1,610,210));
        for(int i=1;i<=120;i++){
            q.push(3,2,610+i,210,800,480);
            q.push(23,2,140,340-i,800,480);
        }
        assert q.poll()==pair(event(2,140,220),event(2,730,210));
        q.push(3,2,730,210,800,480);
        q.push(11,0,50,40,800,480);
        assert q.poll()==0;
        q.push(23,0,140,220,800,480);
        q.push(3,2,715,210,800,480);
        assert q.poll()==pair(event(0,140,220),event(2,715,210));
        q.push(9,1,125,330,800,480);
        q.push(3,0,715,210,800,480);
        assert q.poll()==pair(event(1,125,330),event(0,715,210));
        q.push(9,2,127,335,800,480);
        q.push(21,1,655,240,800,480);
        q.push(21,0,655,240,800,480);
        assert q.poll()==pair(event(2,127,335),event(1,655,240));
        assert q.poll()==pair(0,event(0,655,240));
        q.push(21,1,655,240,800,480);
        assert q.poll()==pair(0,event(1,655,240));
        q.push(21,2,700,300,800,480);
        q.cancel();
        assert q.poll()==pair(event(0,127,335),event(0,655,240));
        assert q.poll()==0;
        q.push(1,1,1,1,800,480);
        q.cancel();
        assert q.poll()==0;
        q.push(1,1,15,25,800,480);
        assert q.poll()==event(1,15,25);
        q.releaseOrphans();
        assert q.poll()==event(0,15,25);
        q.push(1,1,0,0,1,1);
        q.stopped=true;
        assert q.poll()==0;
        Warmup off=new Warmup(false);
        assert off.budgetUs(2,12_000_000L,false)==0 && off.report().startsWith("warm=off ");
        Warmup warm=new Warmup(true);
        assert warm.budgetUs(1,10_000_000L,false)==0;
        assert warm.budgetUs(2,10_000_000L,true)==0;
        assert warm.budgetUs(3,1_749_999L,false)==0;
        assert warm.budgetUs(4,1_750_000L,false)==250;
        warm.record(4,2+256,260_000L,1_750_000L,250);
        assert warm.budgetUs(5,9_000_000L,false)==750;
        warm.record(5,65536+1+512,700_000L,9_000_000L,750);
        assert warm.budgetUs(6,9_000_000L,false)==0;
        assert warm.report().equals("warm=done built=3 hits=3 slices=2 skipped=2 last=5 totalUs=960 peakUs=700 overBudget=1 late=0");
        Warmup slow=new Warmup(true);
        for(int i=2;i<=4;i++)slow.record(i,1,2_500_000L,2_000_000L,500);
        assert slow.budgetUs(5,9_000_000L,false)==0 && slow.report().startsWith("warm=slow ");
        Warmup blocked=new Warmup(true);
        blocked.record(2,-3,5_000L,9_000_000L,750);
        assert blocked.budgetUs(3,9_000_000L,false)==0 && blocked.report().startsWith("warm=stop-3 built=0");
        Warmup stalled=new Warmup(true);
        stalled.record(2,1,8_001_000L,9_000_000L,750);
        assert stalled.budgetUs(3,9_000_000L,false)==0 && stalled.report().startsWith("warm=slow ");
        System.out.println("PASS warm idle budget, B04 exclusion, counters, stop and slow fallback");
        MenuInput.Rates rates=new MenuInput.Rates();
        assert rates.hud().startsWith("— FPS");
        rates.textureUpdated(); // Older callback, outside the measurement.
        assert rates.sample(1,0);
        for(int i=1;i<=90;i++){
            if(i%3!=0)rates.textureUpdated();
            assert rates.sample(i+1,i*1_000_000_000L/90)==(i%45==0);
        }
        assert rates.hud().equals("90.0 FPS\n11.1 ms");
        assert rates.report().equals("rates end=91 spanMs=1000.0 swapFPS=90.0 texFPS=60.0 swaps=90 updates=60");
        // Include a hitch in the active window, then let it roll off.
        assert rates.sample(135,1_530_000_000L);
        assert rates.hud().equals("86.4 FPS\n11.6 ms");
        assert rates.sample(180,2_030_000_000L);
        assert rates.sample(225,2_530_000_000L);
        assert rates.hud().equals("90.0 FPS\n11.1 ms") && rates.report().contains("texFPS=0.0");
        rates.reset();
        assert rates.report().contains("warming up") && rates.hud().startsWith("— FPS");
        assert rates.sample(226,2_550_000_000L);
        assert rates.sample(256,3_050_000_000L);
        assert rates.hud().equals("60.0 FPS\n16.7 ms");
        assert rates.sample(257,4_550_000_000L);
        assert rates.hud().equals("0.7 FPS\n1500.0 ms");
        assert rates.sample(287,5_050_000_000L);
        assert rates.hud().equals("60.0 FPS\n16.7 ms");
        MenuInput.Stats stats=new MenuInput.Stats();
        for(int i=1;i<=101;i++)stats.add(i,i*20_000_000L);
        assert stats.summary().equals("50.0 FPS · P95 20.0 ms · P99 20.0 ms · n=100");
        for(int i=1;i<=180;i++)stats.add(i+101,2020_000_000L+i*10_000_000L);
        assert stats.summary().equals("100.0 FPS · P95 10.0 ms · P99 10.0 ms · n=180");
        assert stats.under10()==0;
        for(int i=1;i<=180;i++)stats.add(i+281,3820_000_000L+i*8333333L);
        assert stats.under10()==180;
        assert stats.summary().startsWith("120.0 FPS");
        long time=3820_000_000L+180*8333333L+1_500_000_000L;
        stats.add(462,time);
        assert stats.details().equals("windowMax=1500.0ms over50ms=1 sessionMax=1500.0ms@462");
        assert stats.summary().contains("P99 8.3 ms");
        for(int i=1;i<=180;i++)stats.add(462+i,time+i*11_000_000L);
        assert stats.details().equals("windowMax=11.0ms over50ms=0 sessionMax=1500.0ms@462");
        stats.resetWindow();
        assert stats.summary().equals("warming up") && stats.under10()==0;
        stats.add(643,time+180*11_000_000L+33_333_334L);
        assert stats.summary().startsWith("30.0 FPS") && stats.details().contains("sessionMax=1500.0ms@462");
        System.out.println("PASS touch, swap and texture rates, rolling windows, stalls and cap resets");
    }
}
