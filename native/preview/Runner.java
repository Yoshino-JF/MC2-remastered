package local.mc2.runner;

import android.app.Activity;
import android.content.Intent;
import android.content.res.AssetManager;
import android.net.Uri;
import android.os.Bundle;
import android.view.View;
import android.view.WindowManager;
import android.webkit.*;
import java.io.*;
import java.util.Collections;

// WebView owns only settings and the installed game's private offline cache.
// The sole play action dispatches to LiveMenu and the ARM64 translator.
public final class Runner extends Activity {
    private static final String HOST="appassets.androidplatform.net";
    private static final int PICK=45;
    private WebView browser;
    private String initialUrl;
    private ValueCallback<Uri[]> pending;
    // Only the packaged runtime is served. Never pass requests through to the internet.
    static WebResourceResponse serve(AssetManager assets, WebResourceRequest req) {
        Uri u = req.getUrl();
        String p = u.getPath();
        if ("GET".equals(req.getMethod()) && "https".equals(u.getScheme()) &&
            HOST.equals(u.getAuthority()) && p != null && p.matches("/[A-Za-z0-9_-]+[.](html|js|css)")) {
            String type = p.endsWith(".js") ? "text/javascript" : p.endsWith(".css") ? "text/css" : "text/html";
            try {
                return new WebResourceResponse(type, "UTF-8", 200, "OK",
                    Collections.singletonMap("Cache-Control", "no-cache"), assets.open(p.substring(1)));
            } catch (IOException missing) { /* handled below */ }
        }
        return new WebResourceResponse("text/plain", "UTF-8", 404, "Not Found",
            Collections.emptyMap(), new ByteArrayInputStream(new byte[0]));
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        browser = new WebView(this);
        browser.setBackgroundColor(0xff000000);
        setContentView(browser);
        WebSettings cfg = browser.getSettings();
        cfg.setJavaScriptEnabled(true);
        cfg.setDomStorageEnabled(true);
        cfg.setAllowFileAccess(false);
        cfg.setAllowContentAccess(false);
        cfg.setBlockNetworkLoads(true);
        browser.addJavascriptInterface(new local.retrodroid.lab.PreviewBridge(this),"RetroPreview");
        AssetManager assets = getApplicationContext().getAssets();
        ServiceWorkerController sw = ServiceWorkerController.getInstance();
        sw.getServiceWorkerWebSettings().setBlockNetworkLoads(true);
        sw.setServiceWorkerClient(new ServiceWorkerClient() {
            @Override public WebResourceResponse shouldInterceptRequest(WebResourceRequest r) {
                return serve(assets, r);
            }
        });
        browser.setWebViewClient(new WebViewClient() {
            @Override public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest r) {
                return serve(assets, r);
            }
            @Override public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest r) {
                return true;
            }
        });
        browser.setWebChromeClient(new WebChromeClient() {
            @Override public boolean onShowFileChooser(WebView v, ValueCallback<Uri[]> callback, FileChooserParams params) {
                if (pending != null) pending.onReceiveValue(null);
                pending = callback;
                Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("*/*").putExtra(Intent.EXTRA_LOCAL_ONLY, true);
                try { startActivityForResult(pick, PICK); }
                catch (android.content.ActivityNotFoundException e) { pending = null; callback.onReceiveValue(null); }
                return true;
            }
        });
        // The game handoff requires a focused foreground owner. A restored
        // launcher belongs behind the existing session and must not relaunch it.
        initialUrl="https://" + HOST + "/index.html"+(state==null?"":"?restore");
    }

    @Override protected void onActivityResult(int code, int result, Intent data) {
        super.onActivityResult(code, result, data);
        if (code != PICK || pending == null) return;
        Uri selected = result == RESULT_OK && data != null ? data.getData() : null;
        ValueCallback<Uri[]> answer = pending;
        pending = null;
        answer.onReceiveValue(selected != null && "content".equals(selected.getScheme()) ? new Uri[]{selected} : null);
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if(focused && initialUrl!=null){
            String url=initialUrl;
            initialUrl=null;
            browser.loadUrl(url);
        }
        if (focused) getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN |
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }
    @Override protected void onPause() { browser.onPause(); super.onPause(); }
    @Override protected void onResume() { super.onResume(); browser.onResume(); }
    @Override protected void onDestroy() {
        if (pending != null) pending.onReceiveValue(null);
        browser.destroy();
        super.onDestroy();
    }
}
