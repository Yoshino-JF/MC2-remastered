package local.retrodroid.lab;

import android.app.Activity;
import android.content.Intent;
import android.webkit.JavascriptInterface;

public final class CacheBridge {
    private final Activity owner;
    private final CachedLibrary data=new CachedLibrary();
    public CacheBridge(Activity owner){this.owner=owner;}
    @JavascriptInterface public synchronized boolean part(int offset,String base64){
        return data.append(offset,base64);
    }
    @JavascriptInterface public synchronized void open(boolean ready){
        byte[] verified=ready?data.finish():null;
        data.reset();
        owner.runOnUiThread(()->{
            if(owner.isDestroyed() || owner.isFinishing() || !owner.hasWindowFocus())return;
            // Keep the library off disk and out of Binder transactions.
            Lab.pending=verified;
            owner.startActivity(new Intent(owner,Lab.class));
        });
    }
}
