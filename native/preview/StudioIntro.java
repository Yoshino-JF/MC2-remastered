package local.retrodroid.lab;

import android.content.res.AssetFileDescriptor;
import android.graphics.SurfaceTexture;
import android.media.MediaPlayer;
import android.view.Gravity;
import android.view.Surface;
import android.view.TextureView;
import android.widget.FrameLayout;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.file.Path;
import java.util.function.Consumer;

// Each clip has its own callbacks, texture and timer. A late completion from a
// skipped clip cannot release its successor or attach the game a second time.
public final class StudioIntro {
    private Clip active;
    StudioIntro(FrameLayout stage,Path opening,boolean bundled,Consumer<String> next){
        this(stage,opening,bundled,82000,next);
    }
    public StudioIntro(FrameLayout stage,Path opening,boolean bundled,int movieTimeoutMs,Consumer<String> next){
        active=new Clip(stage,null,false,7600,first->{
            boolean available=bundled || opening!=null;
            if(!available || first.equals("background") || first.equals("surface-lost")){
                next.accept(first+" movie="+(available?"interrupted":"unavailable"));
                return;
            }
            active=new Clip(stage,opening,true,movieTimeoutMs,second->next.accept(first+" movie="+second));
            active.resume();
        });
    }
    public void resume(){active.resume();}
    public void pause(){active.pause();}
    public void destroy(){active.destroy();}
    public void skip(){active.skip();}
}

// All callbacks run on the activity's main thread. This player never owns the
// game's EGL texture. Remove it and release its audio before starting the game.
final class Clip implements TextureView.SurfaceTextureListener {
    private final FrameLayout stage;
    private final Path opening;
    private final boolean original;
    private final int playbackTimeoutMs;
    private final Consumer<String> next;
    private final TextureView video;
    private final Runnable timeout=()->end("timeout");
    private MediaPlayer player;
    private Surface output;
    private boolean foreground,attached,disposed;
    private String result;

    Clip(FrameLayout stage,Path opening,boolean original,int playbackTimeoutMs,Consumer<String> next){
        this.stage=stage;
        this.opening=opening;
        this.original=original;
        this.playbackTimeoutMs=playbackTimeoutMs;
        this.next=next;
        video=new TextureView(stage.getContext()){
            @Override protected void onMeasure(int width,int height){
                int w=MeasureSpec.getSize(width),h=MeasureSpec.getSize(height);
                int vw=original?854:1920,vh=original?480:1080;
                setMeasuredDimension(Math.min(w,h*vw/vh),Math.min(h,w*vh/vw));
            }
        };
        video.setSurfaceTextureListener(this);
    }
    void resume(){
        if(disposed)return;
        foreground=true;
        if(result!=null){proceed();return;}
        if(attached)return;
        attached=true;
        stage.setOnClickListener(v->skip());
        stage.addView(video,new FrameLayout.LayoutParams(-2,-2,Gravity.CENTER));
        stage.postDelayed(timeout,3500);
    }
    void pause(){
        foreground=false;
        end("background");
    }
    void destroy(){
        foreground=false;
        disposed=true;
        release();
    }
    void skip(){end("skip");}
    private void release(){
        stage.removeCallbacks(timeout);
        if(player!=null){
            MediaPlayer old=player;
            player=null;
            old.release();
        }
        if(output!=null){output.release();output=null;}
    }
    private void end(String reason){
        if(disposed || result!=null)return;
        result=reason;
        release();
        if(foreground)proceed();
    }
    private void proceed(){
        disposed=true;
        stage.setOnClickListener(null);
        stage.setClickable(false);
        video.setSurfaceTextureListener(null);
        stage.removeView(video);
        next.accept(result);
    }
    @Override public void onSurfaceTextureAvailable(SurfaceTexture texture,int w,int h){
        if(disposed || result!=null || player!=null)return;
        try{
            output=new Surface(texture);
            player=new MediaPlayer();
            player.setSurface(output);
            if(opening==null){
                String asset=original?"mc2/opening.mp4":"janfors-presents.mp4";
                try(AssetFileDescriptor file=stage.getContext().getAssets().openFd(asset)){
                    player.setDataSource(file);
                }
            }else{
                try(FileInputStream file=new FileInputStream(opening.toFile())){
                    player.setDataSource(file.getFD());
                }
            }
            player.setOnErrorListener((p,what,extra)->{
                if(p==player)end("error-"+what+"-"+extra);
                return true;
            });
            player.setOnCompletionListener(p->{if(p==player)end("played");});
            player.setOnPreparedListener(p->{
                if(p!=player || !foreground)return;
                stage.removeCallbacks(timeout);
                stage.postDelayed(timeout,playbackTimeoutMs);
                try{p.start();}catch(RuntimeException ex){end("start-failed");}
            });
            player.prepareAsync();
        }catch(IOException | RuntimeException ex){
            // Do not change the view hierarchy from a TextureView draw callback.
            stage.post(()->end("prepare-failed"));
        }
    }
    @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture texture){
        release();
        stage.post(()->end("surface-lost"));
        return true;
    }
    @Override public void onSurfaceTextureSizeChanged(SurfaceTexture texture,int w,int h){}
    @Override public void onSurfaceTextureUpdated(SurfaceTexture texture){}
}
