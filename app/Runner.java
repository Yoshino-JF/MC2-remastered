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
import android.net.ConnectivityManager;
import android.net.NetworkCapabilities;
import android.net.LinkProperties;
import android.net.LinkAddress;
import android.content.pm.PackageManager;
import android.os.Build;
import java.net.Inet4Address;
import org.json.JSONObject;

public final class Runner extends Activity {
    private static final String HOST = "appassets.androidplatform.net";
    private static final int PICK = 45;
    private static final int REPORT = 47;
    private String pendingReport;
    private void notice(String text) {
        android.widget.Toast.makeText(this,text,android.widget.Toast.LENGTH_LONG).show();
    }
    public final class Diagnostics {
        @JavascriptInterface public void record(String report) {
            if(report==null || report.length()>24000)return;
            getSharedPreferences("mc2-diagnostic",MODE_PRIVATE).edit().putString("last",report).apply();
        }
        @JavascriptInterface public void exportLast() {
            runOnUiThread(()->{
                if(isFinishing() || isDestroyed() || pendingReport!=null)return;
                String report=getSharedPreferences("mc2-diagnostic",MODE_PRIVATE).getString("last","");
                if(report.isEmpty()){notice("暂无日志，请先用诊断版运行游戏");return;}
                android.content.pm.PackageInfo web=WebView.getCurrentWebViewPackage();
                pendingReport="MC2 Runner 0.4.7 / API "+Build.VERSION.SDK_INT+
                    " / WebView "+(web==null?"unknown":web.versionName)+"\n"+report+"\n";
                Intent save=new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("text/plain").putExtra(Intent.EXTRA_TITLE,"MC2-diagnostic.txt")
                    .putExtra(Intent.EXTRA_LOCAL_ONLY,true);
                try { startActivityForResult(save,REPORT); }
                catch(android.content.ActivityNotFoundException e){pendingReport=null;notice("没有可用的文件保存器");}
            });
        }
    }
    private WebView browser;
    private ValueCallback<Uri[]> pending;
    private final LocalRoom room = new LocalRoom();
    private Runnable afterPermission;
    private static final int LAN = 46;

    public final class LocalRoom {
        private volatile LanPipe pipe;
        private int generation;
        private void emit(String type,int id,String text) {
            if (isFinishing() || isDestroyed()) return;
            browser.evaluateJavascript("window.mc2Lan?.("+JSONObject.quote(type)+","+id+","+JSONObject.quote(text)+")",null);
        }
        private void shutdown(){
            ++generation;
            if(pipe!=null){pipe.close();pipe=null;}
        }
        private void open(boolean host,String addr,String pin) {
            shutdown();
            int active=generation;
            try {
                ConnectivityManager cm=getSystemService(ConnectivityManager.class);
                for(android.net.Network network:cm.getAllNetworks()){
                    NetworkCapabilities cap=cm.getNetworkCapabilities(network);
                    if(cap==null || !cap.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ||
                       !cap.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_VPN)) continue;
                    LinkProperties lp=cm.getLinkProperties(network);
                    if(lp==null)continue;
                    for(LinkAddress la:lp.getLinkAddresses()){
                        if(!(la.getAddress() instanceof Inet4Address ip) || !ip.isSiteLocalAddress())continue;
                        pipe=new LanPipe(ip,la.getPrefixLength(),(event,id,text)->runOnUiThread(()->{
                            if(active==generation)emit(event,id,text);
                        }));
                        pipe.start(host,addr,pin);
                        return;
                    }
                }
                emit("error",0,"请先连接带私有 IPv4 地址的 Wi-Fi");
            } catch(RuntimeException e){emit("error",0,"无法访问本地网络，请检查 Wi-Fi 与权限");}
        }
        @JavascriptInterface public void start(boolean host,String addr,String pin){
            runOnUiThread(()->{
                if(isFinishing()||isDestroyed())return;
                if(Build.VERSION.SDK_INT>=37 && checkSelfPermission(android.Manifest.permission.ACCESS_LOCAL_NETWORK)!=PackageManager.PERMISSION_GRANTED){
                    afterPermission=()->open(host,addr,pin);
                    requestPermissions(new String[]{android.Manifest.permission.ACCESS_LOCAL_NETWORK},LAN);
                }else open(host,addr,pin);
            });
        }
        @JavascriptInterface public void send(int id,String packet){LanPipe p=pipe;if(p!=null)p.send(id,packet);}
        @JavascriptInterface public void close(){runOnUiThread(this::shutdown);}
    }

    @Override public void onRequestPermissionsResult(int code,String[] names,int[] grants){
        super.onRequestPermissionsResult(code,names,grants);
        if(code!=LAN||afterPermission==null)return;
        Runnable action=afterPermission;afterPermission=null;
        if(grants.length!=0 && grants[0]==PackageManager.PERMISSION_GRANTED)action.run();
        else room.emit("error",0,"局域网权限未授予。仍可选择单人或本地陪练。");
    }

    // Only the packaged runtime is served. Never pass requests through to the internet.
    static WebResourceResponse serve(AssetManager assets, WebResourceRequest req) {
        Uri u = req.getUrl();
        String p = u.getPath();
        if ("GET".equals(req.getMethod()) && "https".equals(u.getScheme()) &&
            HOST.equals(u.getAuthority()) && p != null && p.matches("/[A-Za-z0-9_-]+[.](html|js|wasm|css)")) {
            String type = p.endsWith(".wasm") ? "application/wasm" :
                p.endsWith(".js") ? "text/javascript" : p.endsWith(".css") ? "text/css" : "text/html";
            try {
                return new WebResourceResponse(type, p.endsWith(".wasm") ? null : "UTF-8", 200, "OK",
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
        setContentView(browser);
        WebSettings cfg = browser.getSettings();
        cfg.setJavaScriptEnabled(true);
        cfg.setDomStorageEnabled(true);
        cfg.setAllowFileAccess(false);
        cfg.setAllowContentAccess(false);
        cfg.setBlockNetworkLoads(true);
        cfg.setMediaPlaybackRequiresUserGesture(false);
        browser.addJavascriptInterface(room,"LocalRoom");
        browser.addJavascriptInterface(new Diagnostics(),"Mc2Report");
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
        browser.loadUrl("https://" + HOST + "/index.html?locked&nointro&touchhud");
    }

    @Override protected void onActivityResult(int code, int result, Intent data) {
        super.onActivityResult(code, result, data);
        if(code==REPORT){
            final String report=pendingReport;pendingReport=null;
            Uri uri=result==RESULT_OK && data!=null?data.getData():null;
            if(report==null || uri==null || !"content".equals(uri.getScheme()))return;
            new Thread(()->{
                try {
                    try(OutputStream out=getContentResolver().openOutputStream(uri,"wt")){
                        if(out==null)throw new IOException();
                        out.write(report.getBytes(java.nio.charset.StandardCharsets.UTF_8));
                    }
                    runOnUiThread(()->notice("运行日志已保存"));
                } catch(IOException|RuntimeException e){runOnUiThread(()->notice("日志保存失败，请换一个本地目录"));}
            },"mc2-report").start();
            return;
        }
        if (code != PICK || pending == null) return;
        Uri selected = result == RESULT_OK && data != null ? data.getData() : null;
        ValueCallback<Uri[]> answer = pending;
        pending = null;
        answer.onReceiveValue(selected != null && "content".equals(selected.getScheme()) ? new Uri[]{selected} : null);
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN |
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }
    @Override protected void onPause() { browser.onPause(); super.onPause(); }
    @Override protected void onResume() { super.onResume(); browser.onResume(); }
    @Override protected void onDestroy() {
        room.shutdown();
        afterPermission=null;
        if (pending != null) pending.onReceiveValue(null);
        browser.destroy();
        super.onDestroy();
    }
}
