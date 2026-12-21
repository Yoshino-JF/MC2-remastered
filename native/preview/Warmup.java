package local.retrodroid.lab;

// Render thread only. Compile between swaps and the existing pacing wait.
final class Warmup {
    private String state;
    private int built,hits,slices,late,skipped,last,overs;
    private long total,peak;
    Warmup(boolean enabled){state=enabled?"active":"off";}
    int budgetUs(int frame,long slackNs,boolean guarded){
        if(!state.equals("active") || frame<2)return 0;
        // Leave 1.5 ms for wake-up jitter and indivisible compiles.
        if(guarded || slackNs<1_750_000L){skipped++;return 0;}
        return (int)Math.min(750,(slackNs-1_500_000L)/1000);
    }
    void record(int frame,int result,long elapsed,long slackNs,int budget){
        last=frame;
        slices++;
        total+=elapsed;
        peak=Math.max(peak,elapsed);
        if(elapsed>budget*1000L)overs++;
        if(elapsed>slackNs)late++;
        if(result<0){state="stop"+result;return;}
        built+=result&255;
        hits+=(result>>8)&255;
        if((result&65536)!=0)state="done";
        else if(late>=3 || elapsed>8_000_000L)state="slow";
    }
    String report(){
        return "warm="+state+" built="+built+" hits="+hits+" slices="+slices+" skipped="+skipped+
            " last="+last+" totalUs="+total/1000+" peakUs="+peak/1000+" overBudget="+overs+" late="+late;
    }
}
