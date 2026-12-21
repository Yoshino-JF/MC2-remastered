package local.retrodroid.lab;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Typeface;
import android.content.*;
import android.graphics.SurfaceTexture;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.nio.ByteBuffer;
import java.util.concurrent.locks.LockSupport;

public final class LiveMenu extends Activity implements TextureView.SurfaceTextureListener {
    private native String runWindow(byte[] elf,ByteBuffer bytes,Surface surface,String dir,int width,int height,boolean enhanceText,String textureFile);
    private String session="正在读取存档和音频";
    private void sessionStatus(String value){session=value;}
    private RenderMode mode;
    private static final int cap=RenderMode.DIRECT_FPS;
    private final long interval=RenderMode.intervalNs(cap);
    private String header;
    private String previous="";
    private boolean firstTick,firstSample;
    // Historical state is diagnostic only. A process can disappear while a
    // perfectly healthy session is paused. Never use it as a launch lock.
    private String previousWindow(){
        String phase=prefs.getString("windowPhase","");
        if(phase.isEmpty()){
            String old=prefs.getString("last","");
            return old.endsWith("START window") || old.endsWith("START window interrupted")
                ?"previous=legacy-unfinished exit=unknown\n":"";
        }
        int pid=prefs.getInt("windowPid",0);
        long start=prefs.getLong("windowStart",0);
        String note="previous="+phase;
        if(Build.VERSION.SDK_INT>=30 && pid>0 && start>0){
            try{
                android.app.ActivityManager am=getSystemService(android.app.ActivityManager.class);
                for(android.app.ApplicationExitInfo exit:am.getHistoricalProcessExitReasons(getPackageName(),pid,4)){
                    if(exit.getPid()==pid && exit.getTimestamp()>=start && getPackageName().equals(exit.getProcessName()))
                        return note+" exitReason="+exit.getReason()+" status="+exit.getStatus()+"\n";
                }
            }catch(RuntimeException ignored){ /* Optional OS history must never prevent startup. */ }
        }
        return note+" exit=unknown\n";
    }
    private final MenuInput.Phases phases=new MenuInput.Phases();
    private final MenuInput.TextureGaps textureGaps=new MenuInput.TextureGaps();
    private String logHeader(){
        return header+" cap="+cap+" mode=direct"+phases.report()+"\n"+textureGaps.report()+"\n"+previous;
    }
    private final MenuInput input=new MenuInput();
    private final MenuInput.Stats stats=new MenuInput.Stats();
    private final MenuInput.Rates rates=new MenuInput.Rates();
    private PreviewInput.Payload payload;
    private TextView status,hud;
    private FrameLayout stage;
    static final boolean SHOW_INTRO=false;
    static final boolean PLAYER=false;
    static final boolean BUNDLED=false;
    private boolean embeddedPending=BUNDLED;
    private StudioIntro intro;
    private String introResult="";
    private boolean showHud;
    private int safeLeft,safeTop,safeRight,safeBottom;
    private int hudAnchor,hudScale;
    private static final String[] HUD_POS={"自动","左上","上方居中","右上","左下","下方居中","右下"};
    private static final String[] HUD_SIZE={"标准","紧凑","大号"};
    private AlertDialog actions;
    private SharedPreferences prefs;
    private TextureView view;
    private String report;
    private boolean running;
    private SurfaceTexture sessionTexture,detached;
    private volatile int reattached;
    private int pauses;
    private long pausedNs;
    private boolean resumedFrame;
    private int held,peakFingers,dualFrames;
    private long deadline;
    private Display screen;
    private String refresh="";
    private int events,frames;
    private String lastTap="none";
    private int dp(int v){return Math.round(v*getResources().getDisplayMetrics().density);}
    private void immersive(){
        if(Build.VERSION.SDK_INT>=30){
            WindowInsetsController insets=getWindow().getInsetsController();
            if(insets!=null){
                insets.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                insets.hide(WindowInsets.Type.systemBars());
            }
        }else getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN |
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY |
            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION |
            View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }
    @Override public void onWindowFocusChanged(boolean focus){
        super.onWindowFocusChanged(focus);
        if(focus)immersive();
    }
    private void positionHud(){
        if(hud==null || hud.getWidth()==0 || view.getWidth()==0)return;
        int[] pos=RenderMode.hudPlacement(stage.getWidth(),stage.getHeight(),view.getWidth(),view.getHeight(),
            hud.getWidth(),hud.getHeight(),dp(5),safeLeft,safeTop,safeRight,safeBottom,hudAnchor);
        hud.setX(pos[0]);hud.setY(pos[1]);
    }
    private void saveHud(int anchor,int scale){
        hudAnchor=RenderMode.hudAnchor(anchor);
        hudScale=RenderMode.hudScale(scale);
        prefs.edit().putInt("hudAnchor",hudAnchor).putInt("hudScale",hudScale).apply();
        hud.setTextSize(android.util.TypedValue.COMPLEX_UNIT_DIP,RenderMode.hudDip(hudScale));
        positionHud();
    }
    private void chooseHud(boolean position){
        if(isFinishing() || isDestroyed() || !running)return;
        actions=new AlertDialog.Builder(this)
            .setTitle(position?"性能 HUD 位置":"性能 HUD 字号")
            .setSingleChoiceItems(position?HUD_POS:HUD_SIZE,position?hudAnchor:hudScale,(d,i)->{
                if(position)saveHud(i,hudScale);else saveHud(hudAnchor,i);
                d.dismiss();
            })
            .setNeutralButton("恢复默认布局",(d,i)->saveHud(0,0))
            .setNegativeButton("取消",null).create();
        actions.show();
    }
    private void controls(){
        if(intro!=null){intro.skip();return;}
        if(isFinishing() || isDestroyed() || (actions!=null && actions.isShowing()))return;
        input.cancel();
        if(PLAYER){
            AlertDialog.Builder exit=new AlertDialog.Builder(this)
                .setTitle(running?"退出游戏？":"游戏已停止")
                .setPositiveButton("退出游戏",(d,which)->{input.stop();finish();});
            if(running)exit.setNegativeButton("继续游戏",null);
            else exit.setNeutralButton("复制日志",(d,which)->Preview.copyLog(this,report));
            actions=exit.create();
            actions.show();
            return;
        }
        final String[] items=running
            ?new String[]{"复制日志",showHud?"隐藏性能 HUD":"显示性能 HUD",
                "性能 HUD 位置 · "+HUD_POS[hudAnchor],"性能 HUD 字号 · "+HUD_SIZE[hudScale],"返回启动器"}
            :new String[]{"复制日志","返回启动器"};
        actions=new AlertDialog.Builder(this)
            .setTitle(running?mode.label+" "+mode.width+" × "+mode.height+" · "+cap+" FPS":"运行记录")
            .setItems(items,(d,which)->{
                if(which==items.length-1){input.stop();finish();return;}
                if(which==0)Preview.copyLog(this,report);
                if(which==2 || which==3)chooseHud(which==2);
                if(which==1){
                    showHud=!showHud;
                    prefs.edit().putBoolean("hud",showHud).apply();
                    hud.setVisibility(showHud && running?View.VISIBLE:View.GONE);
                }
            }).setNegativeButton("关闭",null).create();
        actions.show();
    }
    @Override public void onBackPressed(){controls();}
    private void notice(String value){
        hud.setVisibility(View.GONE);
        status.setText(PLAYER?"游戏已停止，点此复制日志或退出。":value+"\n点此复制日志或返回启动器");
        status.setVisibility(View.VISIBLE);
    }
    @Override protected void onCreate(Bundle state){
        super.onCreate(state);
        screen=getWindowManager().getDefaultDisplay();
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if(Build.VERSION.SDK_INT>=30)getWindow().setDecorFitsSystemWindows(false);
        if(Build.VERSION.SDK_INT>=33)getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
            android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,this::controls);
        stage=new FrameLayout(this);
        stage.setBackgroundColor(0xff000000);
        stage.setOnApplyWindowInsetsListener((v,i)->{
            DisplayCutout cutout=i.getDisplayCutout();
            safeLeft=cutout==null?0:cutout.getSafeInsetLeft();
            safeTop=cutout==null?0:cutout.getSafeInsetTop();
            safeRight=cutout==null?0:cutout.getSafeInsetRight();
            safeBottom=cutout==null?0:cutout.getSafeInsetBottom();
            positionHud();return i;
        });
        view=new TextureView(this){
            @Override protected void onMeasure(int width,int height){
                int w=MeasureSpec.getSize(width),h=MeasureSpec.getSize(height);
                // A retained EGL surface keeps its original camera aspect across reattachment.
                if(mode!=null)setMeasuredDimension(mode.fitWidth(w,h),mode.fitHeight(w,h));
                else setMeasuredDimension(RenderMode.viewportWidth(w,h),RenderMode.viewportHeight(w,h));
            }
        };
        view.setOnTouchListener(this::touch);
        prefs=getSharedPreferences("rd-live",MODE_PRIVATE);
        showHud=!PLAYER && prefs.getBoolean("hud",true);
        hudAnchor=RenderMode.hudAnchor(prefs.getInt("hudAnchor",0));
        hudScale=RenderMode.hudScale(prefs.getInt("hudScale",0));
        hud=new TextView(this);
        hud.setTypeface(Typeface.MONOSPACE,Typeface.BOLD);
        hud.setTextSize(android.util.TypedValue.COMPLEX_UNIT_DIP,RenderMode.hudDip(hudScale));
        hud.setIncludeFontPadding(false);hud.setTextColor(0xe6dcffb9);
        hud.setShadowLayer(dp(2),0,1,0xff000000);
        hud.setText(rates.hud());hud.setVisibility(View.GONE);
        hud.setClickable(false);hud.setFocusable(false);hud.setLongClickable(false);
        stage.addView(hud,new FrameLayout.LayoutParams(-2,-2,Gravity.TOP|Gravity.LEFT));
        View.OnLayoutChangeListener place=(v,l,t,r,b,ol,ot,or,ob)->positionHud();
        hud.addOnLayoutChangeListener(place);view.addOnLayoutChangeListener(place);stage.addOnLayoutChangeListener(place);
        status=new TextView(this);status.setTextSize(14);status.setTextColor(0xffe4f6db);
        status.setGravity(Gravity.CENTER);status.setPadding(dp(16),dp(12),dp(16),dp(12));
        status.setBackgroundColor(0xd918261f);status.setOnClickListener(v->controls());
        stage.addView(status,new FrameLayout.LayoutParams(-2,-2,Gravity.CENTER));
        report=prefs.getString("last","暂无日志");
        payload=Preview.pending;Preview.pending=null;
        if(!embeddedPending && payload==null){
            notice("会话已结束。");
        }else if(SHOW_INTRO && state==null){
            status.setVisibility(View.GONE);
            intro=new StudioIntro(stage,BUNDLED?null:payload.opening,BUNDLED,result->{
                intro=null;
                if(isFinishing() || isDestroyed())return;
                introResult=" intro="+result;
                attachGame();
            });
        }else{
            status.setText("正在启动 · 屏幕原生 · "+cap+" FPS");
            attachGame();
        }
        setContentView(stage);immersive();
    }
    private void attachGame(){
        // Register before attachment, so even an immediately available surface
        // starts exactly one session. No guest input, clock or audio during the ident.
        view.setSurfaceTextureListener(this);
        stage.addView(view,0,new FrameLayout.LayoutParams(-2,-2,Gravity.CENTER));
    }
    private boolean touch(View v,MotionEvent e){
        if(!input.ready())return true;
        int a=e.getActionMasked(),w=v.getWidth(),h=v.getHeight();
        // Prevent the render thread polling halfway through a two-finger move.
        synchronized(input){
            if(a==MotionEvent.ACTION_CANCEL){input.cancel();return true;}
            if(a==MotionEvent.ACTION_MOVE){
                for(int i=0;i<e.getPointerCount();i++)
                    input.push(e.getPointerId(i),2,e.getX(i),e.getY(i),w,h);
            }else{
                boolean down=a==MotionEvent.ACTION_DOWN || a==MotionEvent.ACTION_POINTER_DOWN;
                if(!down && a!=MotionEvent.ACTION_UP && a!=MotionEvent.ACTION_POINTER_UP)return true;
                if(a==MotionEvent.ACTION_DOWN)input.releaseOrphans();
                int i=e.getActionIndex();
                input.push(e.getPointerId(i),down?1:0,e.getX(i),e.getY(i),w,h);
                if(a==MotionEvent.ACTION_UP)input.releaseOrphans();
            }
        }
        return true;
    }
    private String touchStats(){
        return " peakFingers="+peakFingers+" dualFrames="+dualFrames+" lastDown="+lastTap+refresh+" under10ms="+stats.under10()+
            "\npauses="+pauses+" pausedMs="+pausedNs/1_000_000L+" reattached="+reattached;
    }

    // Called from the render thread only, with the guest clock and audio held.
    private boolean awaitResume(){
        long start=System.nanoTime();
        if(!input.awaitReady())return false;
        pausedNs+=System.nanoTime()-start;
        pauses++;
        resumedFrame=true;
        return true;
    }

    private boolean updateHud(int submitted,long now){
        stats.add(submitted,now);
        if(rates.sample(submitted,now)){
            refresh=" displayHz="+screen.getRefreshRate();
            String timing=stats.summary()+"\n"+stats.details()+"\n"+rates.report();
            String line=logHeader()+"frames="+frames+" touches="+events+touchStats()+"\n"+timing+"\n"+session;
            if(!firstSample){
                firstSample=true;
                prefs.edit().putString("windowPhase","running").putString("last",line).apply();
            }
            String readout=rates.hud();
            runOnUiThread(()->{
                if(input.stopped || !running)return;
                report=line;
                status.setVisibility(View.GONE);
                hud.setText(readout);hud.setVisibility(showHud?View.VISIBLE:View.GONE);
            });
            return true;
        }
        return false;
    }

    // -2 asks native code to suspend and retry the same completed frame.
    private long buttonSizes(){return prefs.getLong("controlSizes",prefs.getInt("buttonSizes",0));}
    private void saveButtonSizes(long value){prefs.edit().putLong("controlSizes",value).apply();}
    private void controlBounds(long weapon,long stick){input.controlBounds(weapon,stick);}
    private long nextFrame(int completed,int drop,long swapNs){
        if(!firstTick && completed>0){
            firstTick=true;
            prefs.edit().putString("windowPhase","first-tick").putString("last",logHeader()+"completed="+completed).apply();
        }
        if(input.stopped)return -1L;
        if(!input.ready())return -2L;
        long now=System.nanoTime();
        long entered=now,parkNs=0;
        phases.end(now,resumedFrame?-1:swapNs);
        if(resumedFrame){
            resumedFrame=false;
            textureGaps.reset();
            deadline=now;
            stats.resetAfterPause();
            rates.reset();
        }else if(completed==0){deadline=now;}
        else{
            frames=completed;
            if(updateHud(completed,now)){
                // Formatting and queuing the HUD consumed part of this frame's budget.
                now=System.nanoTime();
            }
            long beforePark=now;
            while(now<deadline && input.ready()){
                LockSupport.parkNanos(deadline-now);
                now=System.nanoTime();
            }
            parkNs=now-beforePark;
        }
        long packet=input.pollFrame();
        if(packet<0)return packet;
        deadline=RenderMode.nextDeadline(deadline,now,interval);
        for(int slot=0;slot<2;slot++){
            int event=(int)(packet>>>(32*slot));
            if(event==0)continue;
            events++;
            if((event>>>20)==2){
                held|=1<<slot;
                lastTap=slot+"/"+((event>>>10)&1023)+","+(event&1023)+"@"+completed;
            }else if((event>>>20)==1)held&=~(1<<slot);
        }
        peakFingers=Math.max(peakFingers,Integer.bitCount(held));
        if(held==3)dualFrames++;
        phases.begin(entered,System.nanoTime(),parkNs,cap,false);
        return packet;
    }
    @Override public void onSurfaceTextureAvailable(SurfaceTexture texture,int width,int height){
        if(input.stopped)return;
        if(running){
            // The EGL producer still owns the original queue. Restore its
            // consumer rather than starting a second game or a second EGL context.
            if(detached==null)return;
            SurfaceTexture retained=detached;
            if(texture!=retained)view.setSurfaceTexture(retained);
            detached=null;
            reattached++;
            view.post(()->{
                if(!input.stopped && running && detached==null && view.getSurfaceTexture()==retained){
                    retained.setDefaultBufferSize(mode.width,mode.height);
                    input.attached(true);
                }
            });
            return;
        }
        if(!embeddedPending && payload==null)return;
        if(!Preview.busy.compareAndSet(false,true)){
            notice("上一会话正在结束，请返回启动器后重试。");return;
        }
        try{
            startWindow(texture,width,height);
        }catch(RuntimeException | OutOfMemoryError failure){
            input.stop();
            running=false;sessionTexture=null;
            Preview.busy.set(false);
            report="FAIL window setup "+failure.getClass().getSimpleName();
            notice("无法创建游戏窗口，请返回启动器。");
        }
    }
    private void startWindow(SurfaceTexture texture,int width,int height){
        // Use actual view pixels once. Keep EGL dimensions stable across reattachment.
        mode=RenderMode.direct(width,height);
        header="MC2 0.8.0 · Android "+Build.VERSION.SDK_INT+" · "+Build.MODEL+" · JIT 128 MiB"+
            "\nGLES2 window "+mode.width+"x"+mode.height+" input=800x480 startCap="+cap+" sinc=32 glyph=2"+introResult;
        running=true;
        sessionTexture=texture;
        input.attached(true);
        texture.setDefaultBufferSize(mode.width,mode.height);
        PreviewInput.Payload data=payload;payload=null;embeddedPending=false;
        report=logHeader()+"START window";
        Surface surface=new Surface(texture);
        try{
            new Thread(()->renderWindow(data,surface),"RetroDroid-Direct").start();
        }catch(RuntimeException | OutOfMemoryError failure){
            surface.release();
            throw failure;
        }
    }
    private PreviewInput.Payload readEmbedded() throws java.io.IOException{
        // The base APK is monolithic. openFd supplies the entry's absolute
        // offset, while an independent channel avoids asset-relative seeks.
        try(android.content.res.AssetFileDescriptor pack=getAssets().openFd("mc2/data.bin");
            java.io.FileInputStream apk=new java.io.FileInputStream(getApplicationInfo().sourceDir);
            java.io.InputStream lib=getAssets().open("mc2/guest.bin")){
            return PreviewInput.embedded(lib,apk.getChannel(),pack.getStartOffset(),pack.getLength());
        }
    }
    private void renderWindow(PreviewInput.Payload data,Surface surface){
        String result,log;
        try{
            try{
                previous=previousWindow();
                prefs.edit().putLong("windowStart",System.currentTimeMillis())
                    .putInt("windowPid",android.os.Process.myPid()).putString("windowPhase","opening")
                    .putString("last",logHeader()+"START window").commit();
                if(input.stopped)result="STOP before window";
                else{
                    if(BUNDLED)data=readEmbedded();
                    System.loadLibrary("retro_cpu");System.loadLibrary("retro_preview");
                    result=runWindow(data.elf,data.bytes,surface,Preview.profile(this),mode.width,mode.height,true,PLAYER?"":TextureMenu.path(this));
                }
            }catch(Throwable e){result="FAIL "+e.getClass().getSimpleName();}
            log=logHeader()+result+"\ncompleted="+frames+" events="+events+touchStats()+"\n"+stats.summary()+"\n"+stats.details()+"\n"+rates.report()+"\n"+session;
            try{
                prefs.edit().remove("windowPhase").remove("windowPid").remove("windowStart").putString("last",log).commit();
            }catch(RuntimeException ignored){ /* A diagnostic write cannot own the window. */ }
        }finally{
            try{surface.release();}finally{Preview.busy.set(false);}
        }
        boolean stoppedNormally=result.startsWith("STOP");
        runOnUiThread(()->{
            running=false;
            sessionTexture=null;
            if(detached!=null){detached.release();detached=null;}
            if(isFinishing() || isDestroyed())return;
            report=log;
            if(PLAYER && stoppedNormally){finish();return;}
            notice(log.contains("FAIL")?"原生运行中止，请复制日志。":"会话已结束。");
        });
    }
    @Override public void onSurfaceTextureSizeChanged(SurfaceTexture texture,int w,int h){
        if(mode!=null)texture.setDefaultBufferSize(mode.width,mode.height);
    }
    @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture texture){
        if(!running || texture!=sessionTexture)return true;
        input.attached(false);
        // Retain the consumer until it is handed back or EGL has shut down.
        detached=texture;
        return false;
    }
    @Override public void onSurfaceTextureUpdated(SurfaceTexture texture){
        if(input.ready())textureGaps.add(System.nanoTime());
        rates.textureUpdated();
    }
    @Override protected void onDestroy(){
        if(intro!=null){intro.destroy();intro=null;}
        input.stop();
        if(actions!=null)actions.dismiss();
        super.onDestroy();
    }
    @Override protected void onResume(){
        super.onResume();
        input.foreground(true);
        if(intro!=null)intro.resume();
    }
    @Override protected void onPause(){
        if(intro!=null)intro.pause();
        if(isFinishing())input.stop();
        else input.foreground(false);
        super.onPause();
    }
}
