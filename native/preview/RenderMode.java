package local.retrodroid.lab;

// Physical pixels for the EGL surface, independent of the displayed view size.
final class RenderMode {
    static final int DIRECT_FPS=60;
    // The guest derives its own projection and edge-anchored UI from the surface.
    // Keep the old fit on tablets and bound very long windows to the tested range.
    private static final RenderMode MIN_FRAME=new RenderMode(16,9,"原生");
    private static final RenderMode MAX_FRAME=new RenderMode(20,9,"原生");
    static int viewportWidth(int w,int h){return MAX_FRAME.fitWidth(w,h);}
    static int viewportHeight(int w,int h){return MIN_FRAME.fitHeight(w,h);}
    // onMeasure already rounded the aspect fit. A second fit can lose a column.
    static RenderMode direct(int w,int h){
        if(w<h || h<320 || w>8192 || h>4320 || w>3*h || (long)w*h>16777216)
            return new RenderMode(1280,720,"兼容回退");
        return new RenderMode(w,h,"原生");
    }
    // Owned by the EGL worker. Publish the last applied margin for the HUD.
    // Pick once per simulation tick, so both views keep their intended spacing.
    static final class Presentation {
        // A paired tick's first view has just 5.56 ms of the 16.67 ms
        // simulation budget. Leave the common path unchanged. Only sustained
        // misses may borrow up to 9.72 ms, still below one 90 Hz interval.
        static final long MAX=2_777_778L, MIN=777_778L, LIMIT=9_722_222L;
        private volatile long applied=MAX;
        private long next=MAX,previous;
        private int good,earlyMisses,earlyCount,earlyLate;
        private long peakLate;
        private volatile String earlyReport="earlySlot sampling";
        long begin(long deadline){
            if(previous==0 || deadline<=previous || deadline-previous>25_000_000L){
                next=MAX;
                good=earlyMisses=earlyCount=earlyLate=0;
                peakLate=0;
                earlyReport="earlySlot sampling";
            }
            previous=deadline;
            applied=next;
            return applied;
        }
        void swapped(long ready,long due,long submit,long end,boolean mixed,int leadNs){
            // At 60 -> 90 only the first view of a two-view tick is due
            // 5.56 ms after the logic tick starts. A slow swap on the other
            // slots must not erase a margin earned by repeated misses here.
            boolean early=mixed && leadNs>8_000_000;
            if(early){
                if(ready>due){
                    earlyLate++;earlyMisses++;
                    peakLate=Math.max(peakLate,ready-due);
                }else earlyMisses=0;
                if(++earlyCount==30){
                    earlyReport="earlySlot n=30 late="+earlyLate+" peakUs="+peakLate/1000;
                    earlyCount=earlyLate=0;peakLate=0;
                }
            }
            // Late preparation, a scheduler stall or a long swap interrupts
            // the streak. Recover faster than we reduce the margin.
            if(ready>=due || submit-due>750_000L || end-submit>3_000_000L){
                good=0;
                if(early && earlyMisses>=2){
                    next=Math.min(LIMIT,applied+500_000L);
                    earlyMisses=0;
                }else next=Math.max(applied,Math.min(MAX,applied+500_000L));
            }else if(mixed && due-ready>=1_500_000L){
                if(++good>=30){
                    next=Math.max(MIN,applied-250_000L);
                    good=0;
                }
            }else if(mixed || due-ready<500_000L)good=0;
        }
        long marginUs(){return applied/1000;}
        String report(){return earlyReport;}
    }
    static int fps(int requested){
        return requested==90 || requested==120?90:60;
    }
    static int sessionRate(int requested,boolean drop){
        if(requested==30)return 30;
        return drop?60:fps(requested);
    }
    static long intervalNs(int requested){
        int hz=requested==30?30:fps(requested);
        return (1_000_000_000L+hz-1)/hz;
    }
    static long fixedDeadline(long previous,long now){
        long step=intervalNs(60);
        return (now-previous>=step?now:previous)+step;
    }
    static long nextDeadline(long previous,long now,long interval){
        // Drop late frames rather than compressing two starts into a sub-10 ms step.
        if(now-previous>=interval)return now+interval;
        return Math.max(previous+interval,now+intervalNs(90));
    }
    static float refreshHint(int requested,int api,float[] supported){
        int target=fps(requested);
        if(api>=34)return target;
        float best=0;
        for(float rate:supported){
            if(Math.abs(rate-target)<0.5f)return rate;
            if(rate>target && (best==0 || rate<best))best=rate;
        }
        return best;
    }
    final int width,height;
    // Put the readout in unused space first. Never change the surface or input bounds.
    static int[] hudPosition(int w,int h,int vw,int vh,int rw,int rh,int margin,int left,int top,int right){
        int side=(w-vw)/2,band=(h-vh)/2;
        int y=top+margin;
        if(side>=left+rw+2*margin)return new int[]{(side+left-rw)/2,y};
        if(side>=right+rw+2*margin)return new int[]{w-(side+right+rw)/2,y};
        if(band>=top+rh+2*margin)return new int[]{(w-rw)/2,(band+top-rh)/2};
        int x=Math.min(w-right-rw-margin,Math.max(left+margin,side+vw/5));
        return new int[]{Math.max(0,x),Math.max(y,band+margin)};
    }
    static int hudAnchor(int value){return value>=1 && value<=6?value:0;}
    static int hudScale(int value){return value>=1 && value<=2?value:0;}
    static int hudDip(int scale){return switch(hudScale(scale)){case 1->8;case 2->13;default->10;};}
    // Presets are relative to the display, never the guest's touch rectangle.
    // Keep the original automatic position if it fits the current cutout.
    static int[] hudPlacement(int w,int h,int vw,int vh,int rw,int rh,int margin,
                              int left,int top,int right,int bottom,int anchor){
        int x0=left+margin,y0=top+margin;
        int x1=w-right-margin-rw,y1=h-bottom-margin-rh;
        if(x1<x0){x0=Math.min(left,Math.max(0,w-rw));x1=Math.max(x0,w-right-rw);}
        if(y1<y0){y0=Math.min(top,Math.max(0,h-rh));y1=Math.max(y0,h-bottom-rh);}
        int slot=hudAnchor(anchor);
        if(slot==0){
            int[] pos=hudPosition(w,h,vw,vh,rw,rh,margin,left,top,right);
            return new int[]{Math.max(x0,Math.min(x1,pos[0])),Math.max(y0,Math.min(y1,pos[1]))};
        }
        int x=switch((slot-1)%3){case 0->x0;case 1->(x0+x1)/2;default->x1;};
        return new int[]{x,slot<=3?y0:y1};
    }
    final String label;
    private RenderMode(int w,int h,String name){width=w;height=h;label=name;}
    static RenderMode choose(int preset,int displayWidth,int displayHeight){
        switch(preset){
            case 1:return new RenderMode(800,480,"原画 1×");
            case 1080:return new RenderMode(1920,1080,"1080p");
            case 2160:return new RenderMode(3840,2160,"4K");
            case 0:
                int w=Math.max(displayWidth,displayHeight),h=Math.min(displayWidth,displayHeight);
                if(h>=320 && w<=8192 && h<=4320 && w<=3*h && (long)w*h<=16777216)
                    return new RenderMode(w,h,"设备原生");
                return new RenderMode(1600,960,"设备尺寸不支持，已回退 2×");
            default:return new RenderMode(1600,960,"高清 2×");
        }
    }
    int fitWidth(int availableW,int availableH){
        return Math.min(availableW,Math.round(availableH*width/(float)height));
    }
    int fitHeight(int availableW,int availableH){
        return Math.min(availableH,Math.round(availableW*height/(float)width));
    }
}
