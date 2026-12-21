package local.retrodroid.lab;

import android.app.Activity;
import android.content.Intent;
import android.webkit.JavascriptInterface;

public final class PreviewBridge {
    private final Activity owner;
    private final PreviewInput input;
    private final OpeningCache movie;
    public PreviewBridge(Activity a){
        owner=a;
        input=new PreviewInput(a.getCacheDir().toPath());
        movie=new OpeningCache(a.getCacheDir().toPath());
    }
    @JavascriptInterface public synchronized boolean cached(){return input.cached();}
    @JavascriptInterface public synchronized boolean part(int offset,String s){return input.library(offset,s);}
    @JavascriptInterface public synchronized boolean begin(){return input.start();}
    @JavascriptInterface public synchronized boolean append(int offset,String s){return input.append(offset,s);}
    @JavascriptInterface public synchronized boolean needsMovie(){return LiveMenu.SHOW_INTRO && movie.needsData();}
    @JavascriptInterface public synchronized boolean moviePart(int offset,String s){return movie.append(offset,s);}
    @JavascriptInterface public synchronized void cancel(){input.clear();movie.reset();}
    @JavascriptInterface public String textureStatus(){return TextureMenu.summary(owner);}
    @JavascriptInterface public void textureMenu(){
        if(LiveMenu.PLAYER)return;
        owner.runOnUiThread(()->{
            if(!owner.isDestroyed() && !owner.isFinishing() && owner.hasWindowFocus() && !Preview.busy.get())
                owner.startActivity(new Intent(owner,TextureMenu.class));
        });
    }
    @JavascriptInterface public void saves(){
        if(LiveMenu.PLAYER)return;
        owner.runOnUiThread(()->{
            if(!owner.isDestroyed() && !owner.isFinishing() && owner.hasWindowFocus() && !Preview.busy.get())
                owner.startActivity(new Intent(owner,Preview.class));
        });
    }
    @JavascriptInterface public void copyLast(){
        owner.runOnUiThread(()->Preview.copyLog(owner,owner.getSharedPreferences("rd-live",0).getString("last","")));
    }
    @JavascriptInterface public boolean hud(){return owner.getSharedPreferences("rd-live",0).getBoolean("hud",true);}
    @JavascriptInterface public void setHud(boolean visible){
        owner.getSharedPreferences("rd-live",0).edit().putBoolean("hud",visible).apply();
    }
    @JavascriptInterface public synchronized boolean showMenu(){
        PreviewInput.Payload p=input.finish();
        if(p==null || Preview.busy.get())return false;
        p.opening=movie.take();
        owner.runOnUiThread(()->{
            if(owner.isDestroyed() || owner.isFinishing() || !owner.hasWindowFocus() || Preview.pending!=null)return;
            Preview.pending=p;
            owner.startActivity(new Intent(owner,LiveMenu.class));
            if(LiveMenu.PLAYER)owner.finish();
        });
        return true;
    }
}
