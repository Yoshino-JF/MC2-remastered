package local.retrodroid.lab;

import java.util.function.*;

// Host substitutes model only the Android callbacks used by StudioIntro.
class SurfaceTexture {}
class Gravity { static int CENTER=17; }
class Surface {
    static int count;
    Surface(SurfaceTexture t){count++;}
    void release(){count--;}
}
class AssetFileDescriptor implements AutoCloseable { boolean original; public void close(){} }
class TextureView {
    interface SurfaceTextureListener {
        void onSurfaceTextureAvailable(SurfaceTexture texture,int w,int h);
        boolean onSurfaceTextureDestroyed(SurfaceTexture texture);
        void onSurfaceTextureSizeChanged(SurfaceTexture texture,int w,int h);
        void onSurfaceTextureUpdated(SurfaceTexture texture);
    }
    static class MeasureSpec { static int getSize(int d){return d;} }
    TextureView(FrameLayout v){}
    Clip listener;
    void setSurfaceTextureListener(SurfaceTextureListener l){listener=(Clip)l;}
    protected void onMeasure(int w,int h){}
    int width,height;
    void setMeasuredDimension(int w,int h){width=w;height=h;}
}
class FrameLayout {
    static class LayoutParams {LayoutParams(int w,int h,int g){}}
    TextureView video;
    Runnable timer,posted;long delay;
    Consumer<Object> click;
    boolean missing;
    FrameLayout getContext(){return this;}
    FrameLayout getAssets(){return this;}
    AssetFileDescriptor openFd(String name)throws java.io.IOException{
        assert name.equals("janfors-presents.mp4")||name.equals("mc2/opening.mp4");
        if(missing)throw new java.io.IOException();
        var asset=new AssetFileDescriptor();asset.original=name.equals("mc2/opening.mp4");return asset;
    }
    void addView(TextureView v,LayoutParams l){assert video==null;video=v;}
    void removeView(TextureView v){assert v==video;video=null;}
    void setOnClickListener(Consumer<Object> c){click=c;}
    void setClickable(boolean b){}
    void postDelayed(Runnable r,long ms){timer=r;delay=ms;}
    void post(Runnable r){posted=r;}
    void removeCallbacks(Runnable r){if(timer==r)timer=null;}
}
class MediaPlayer {
    static MediaPlayer last;
    Consumer<MediaPlayer> prepared,completion;
    interface Err {boolean call(MediaPlayer p,int a,int b);}
    Err error;
    boolean started,released;
    MediaPlayer(){last=this;}
    void setSurface(Surface s){}
    void setDataSource(AssetFileDescriptor f){movie=f.original;}
    void setDataSource(java.io.FileDescriptor f){assert f.valid();movie=true;}
    boolean movie;
    void setOnPreparedListener(Consumer<MediaPlayer> l){prepared=l;}
    void setOnCompletionListener(Consumer<MediaPlayer> l){completion=l;}
    void setOnErrorListener(Err l){error=l;}
    void prepareAsync(){}
    void start(){assert !released;started=true;}
    void release(){assert !released;released=true;}
}
public final class IntroHostTest {
    static final SurfaceTexture surf=new SurfaceTexture();
    static MediaPlayer prepare(StudioIntro intro,FrameLayout st,boolean movie){
        st.video.onMeasure(2436,1120);
        assert st.video.width==(movie?1992:1991) && st.video.height==1120;
        assert st.delay==3500;
        Clip clip=st.video.listener;
        clip.onSurfaceTextureAvailable(surf,1900,1080);
        MediaPlayer p=MediaPlayer.last;
        assert p.movie==movie;
        p.prepared.accept(p);
        assert p.started && st.delay==(movie?82000:7600);
        return p;
    }
    static void finish(StudioIntro intro,FrameLayout st,MediaPlayer p,String reason){
        switch(reason){
        case "played" -> p.completion.accept(p);
        case "skip" -> st.click.accept(null);
        case "error-1-99" -> p.error.call(p,1,99);
        case "timeout" -> st.timer.run();
        case "background" -> {intro.pause();assert p.released;intro.resume();}
        case "surface-lost" -> {assert st.video.listener.onSurfaceTextureDestroyed(surf);st.posted.run();}
        case "destroy" -> intro.destroy();
        default -> throw new AssertionError(reason);
        }
        assert p.released;
        p.completion.accept(p);p.error.call(p,2,0);p.prepared.accept(p);
    }
    public static void main(String[] args)throws Exception{
        var temp=java.nio.file.Files.createTempFile(java.nio.file.Path.of(args[0]),"fd-check-",".tmp");
        var actions=new String[]{"played","skip","error-1-99","timeout","background","surface-lost","destroy"};
        int cases=0;
        for(boolean bundled:new boolean[]{true,false})for(String first:actions)for(String second:actions){
            FrameLayout st=new FrameLayout();
            var calls=new java.util.ArrayList<String>();
            var intro=new StudioIntro(st,bundled?null:temp,bundled,r->{assert Surface.count==0 && st.video==null;calls.add(r);});
            intro.resume();intro.resume();
            MediaPlayer p=prepare(intro,st,false);
            finish(intro,st,p,first);
            String expected=first+" movie=interrupted";
            boolean two=!first.equals("destroy")&&!first.equals("background")&&!first.equals("surface-lost");
            if(two){
                assert calls.isEmpty();
                MediaPlayer m=prepare(intro,st,true);
                p.completion.accept(p);assert !m.released;
                finish(intro,st,m,second);
                expected=first+" movie="+second;
            }
            intro.resume();intro.skip();intro.destroy();
            if(first.equals("destroy") || (two && second.equals("destroy"))) assert calls.isEmpty();
            else assert calls.equals(java.util.List.of(expected)):calls+" expected "+expected;
            assert st.timer==null && Surface.count==0;
            cases++;
        }
        java.nio.file.Files.delete(temp);
        for(boolean missing:new boolean[]{false,true}){
            FrameLayout st=new FrameLayout();
            var calls=new java.util.ArrayList<String>();
            StudioIntro intro=new StudioIntro(st,missing?temp:null,false,calls::add);
            intro.resume();intro.skip();
            if(missing){st.video.listener.onSurfaceTextureAvailable(surf,1900,1080);st.posted.run();}
            assert calls.equals(java.util.List.of("skip movie="+(missing?"prepare-failed":"unavailable"))):calls;
            assert Surface.count==0;
        }
        FrameLayout st=new FrameLayout();
        var calls=new java.util.ArrayList<String>();
        StudioIntro intro=new StudioIntro(st,null,true,calls::add);
        intro.resume();intro.skip();intro.skip();intro.skip();
        assert calls.equals(java.util.List.of("skip movie=skip"));
        System.out.println("PASS "+cases+" paired lifecycle cases, double tap, missing cache, file lost, stale callbacks");
    }
}
