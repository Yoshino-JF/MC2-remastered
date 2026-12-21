package local.retrodroid.lab;

import android.app.Activity;
import android.os.Bundle;
import android.os.Build;
import android.content.*;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

public final class Lab extends Activity {
    private static native String check(byte[] elf);
    private static final int GREEN=0xffbde795, TEXT=0xfff1f5eb, MUTED=0xffacbbb3, BG=0xff101714;
    private static final int SIZE=CachedLibrary.SIZE;
    static byte[] pending;
    private byte[] cached;
    private boolean embedded;
    private final ExecutorService pool=Executors.newSingleThreadExecutor();
    private TextView status, detail, raw;
    private Button self, select, copy;
    private LinearLayout body;
    private SharedPreferences prefs;
    private int dp(int d){return Math.round(getResources().getDisplayMetrics().density*d);}
    private GradientDrawable shape(int color){
        GradientDrawable bg=new GradientDrawable();bg.setColor(color);bg.setCornerRadius(dp(14));return bg;
    }
    private TextView line(String str,int size,int color,int top){
        TextView t=new TextView(this);
        t.setText(str);t.setTextSize(size);t.setTextColor(color);t.setLineSpacing(dp(2),1);
        LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(-1,-2);p.topMargin=dp(top);
        body.addView(t,p);return t;
    }
    private Button button(String label,boolean primary,View.OnClickListener click){
        Button b=new Button(this);b.setText(label);b.setTextSize(16);b.setAllCaps(false);
        b.setTextColor(primary?BG:TEXT);b.setBackground(shape(primary?GREEN:0xff26362f));
        b.setOnClickListener(click);b.setMinimumHeight(dp(52));
        LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(-1,-2);p.topMargin=dp(12);
        body.addView(b,p);return b;
    }
    @Override public void onCreate(Bundle saved){
        super.onCreate(saved);
        embedded="local.mc2.runner".equals(getPackageName());
        cached=pending;pending=null;
        prefs=getSharedPreferences("diagnostic",MODE_PRIVATE);
        ScrollView scroll=new ScrollView(this);scroll.setBackgroundColor(BG);
        scroll.setOnApplyWindowInsetsListener((v,i)->{
            v.setPadding(i.getSystemWindowInsetLeft(),i.getSystemWindowInsetTop(),
                         i.getSystemWindowInsetRight(),i.getSystemWindowInsetBottom());return i;
        });
        body=new LinearLayout(this);body.setOrientation(LinearLayout.VERTICAL);
        body.setPadding(dp(24),dp(24),dp(24),dp(32));scroll.addView(body);setContentView(scroll);
        line("RETRODROID    /    LAB  01",13,GREEN,0).setTypeface(Typeface.MONOSPACE,Typeface.BOLD);
        line("原生转译测试",30,TEXT,12).setTypeface(Typeface.DEFAULT_BOLD);
        line(embedded?"ARMv7  →  ARM64     ·     启动器 "+version():"ARMv7  →  ARM64     ·     0.5.0 实验版",14,MUTED,3);
        status=line("准备就绪",21,TEXT,26);status.setTypeface(Typeface.DEFAULT_BOLD);
        detail=line("先运行核心自检。通过后，可选择本地 MC2 1.0.5 安装包，测试游戏库初始化与校验计算。",15,MUTED,6);
        self=button("运行核心自检",false,v->run(null));
        select=button("选择 MC2 安装包并测试",true,v->{
            Intent i=new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            try{startActivityForResult(i,41);}catch(ActivityNotFoundException e){detail.setText("系统文件选择器不可用。");}
        });
        line("本地诊断",16,TEXT,26).setTypeface(Typeface.DEFAULT_BOLD);
        raw=line("",13,GREEN,10);raw.setTypeface(Typeface.MONOSPACE);raw.setTextIsSelectable(true);
        raw.setPadding(dp(16),dp(14),dp(16),dp(14));raw.setBackground(shape(0xff1b2822));
        copy=button("复制测试结果",false,v->{
            getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("RetroDroid",raw.getText()));
            Toast.makeText(this,"已复制",Toast.LENGTH_SHORT).show();
        });
        line((embedded?"仅在本机读取已导入的游戏库，不更改存档。":"无需数据包或联网。只读取你选中的 APK，不安装原游戏，不访问存档。")+"cold 是初始化到首次校验的时间，warm 是随后 8 轮校验的平均时间。单位为微秒，结果不代表游戏帧率。",13,MUTED,16);
        String prior=prefs.getString("report","");
        raw.setText(prior.isEmpty()?device()+"\n尚未测试":prior);
        if(prefs.getBoolean("running",false)){
            status.setText("上次测试中断");
            detail.setText("已保留最后执行阶段。可复制测试结果，或重新运行自检。");
        } else if(!prior.isEmpty())status.setText("已保留上次结果");
        copy.setEnabled(!prior.isEmpty());
        if(embedded){
            select.setVisibility(View.GONE);
            self.setText(cached==null?"重新自检":"重新测试");
            button("返回启动器",false,v->finish());
            if(saved==null && !prefs.getBoolean("running",false))run(null);
            else if(!prefs.getBoolean("running",false))detail.setText("可返回启动器重新读取缓存。");
        }
    }
    private String version(){
        try{return getPackageManager().getPackageInfo(getPackageName(),0).versionName;}
        catch(android.content.pm.PackageManager.NameNotFoundException e){return "?";}
    }
    private String device(){
        return (embedded?"MC2 "+version()+" · ":"RetroDroid lab1 · ")+"Android "+Build.VERSION.SDK_INT+"\n"+Build.MANUFACTURER+" "+Build.MODEL;
    }
    private byte[] load(Uri uri)throws Exception{
        File tmp=File.createTempFile("libcheck-", ".apk",getCacheDir());
        try{
            try(InputStream in=getContentResolver().openInputStream(uri);OutputStream out=new FileOutputStream(tmp)){
                if(in==null)throw new IOException();
                byte[] buf=new byte[65536];long total=0;
                for(int n;(n=in.read(buf))!=-1;){
                    if((total+=n)>128L*1024*1024)throw new IOException("size");
                    out.write(buf,0,n);
                }
            }
            try(ZipFile zip=new ZipFile(tmp)){
                ZipEntry z=zip.getEntry("lib/armeabi-v7a/libsandstorm2.so");
                if(z==null || z.getSize()!=SIZE)throw new IOException("version");
                byte[] b=new byte[SIZE];
                try(DataInputStream in=new DataInputStream(zip.getInputStream(z))){
                    in.readFully(b);if(in.read()!=-1)throw new IOException("length");
                }
                if(!CachedLibrary.matches(b))throw new IOException("hash");
                return b;
            }
        }finally{if(!tmp.delete())tmp.deleteOnExit();}
    }
    private void stage(String text){
        prefs.edit().putBoolean("running",true).putString("report",device()+"\n"+text).commit();
        runOnUiThread(()->{if(!isDestroyed())raw.setText(device()+"\n"+text);});
    }
    private void run(Uri uri){
        self.setEnabled(false);select.setEnabled(false);copy.setEnabled(false);
        status.setText("测试中…");status.setTextColor(TEXT);
        detail.setText("正在本机运行，请保持应用在前台。");
        pool.execute(()->{
            String report="",msg="";boolean pass=false;
            try{
                stage("LOAD · ARM64");
                System.loadLibrary("retro_cpu");System.loadLibrary("retro_lab");
                stage("SELF · ARM / Thumb / HLE");
                report=check(null);
                if(!report.startsWith("PASS"))msg="核心自检未通过，已停止后续测试。";
                else if(embedded && cached==null){
                    pass=true;report+="\nSKIP MC2 · no matching cached library";
                    msg="核心自检通过。未找到匹配的 1.0.5 缓存，已跳过游戏库测试。原有数据未改动。";
                }
                else if(uri==null && !embedded){pass=true;msg="暂停恢复、模式切换和模拟系统调用通过。可以继续选择游戏安装包。";}
                else{
                    stage(report+"\nREAD · MC2 1.0.5");
                    byte[] elf=embedded?cached:load(uri);
                    stage(report+"\nBOOT · ELF / HLE / checksum");
                    String result=check(elf);
                    report+="\n"+result;
                    pass=result.startsWith("PASS");
                    msg=pass?"游戏库初始化完成，两种执行器的校验结果一致。尚未测试关卡渲染。":"游戏库测试失败，请保留诊断结果。";
                }
            }catch(IOException|SecurityException e){
                report+="\nFAIL input · "+e.getClass().getSimpleName();
                msg="无法读取匹配的游戏库。请选择原版 1.0.5 APK，勿选启动器或数据包。";
            }catch(Throwable t){
                report+="\nFAIL "+t.getClass().getSimpleName();msg="核心无法启动，请保留诊断结果。";
            }
            String log=device()+"\n"+report, message=msg;boolean ok=pass;
            prefs.edit().putBoolean("running",false).putString("report",log).commit();
            runOnUiThread(()->{
                if(isDestroyed())return;
                status.setText(ok?(cached==null&&embedded?"仅自检通过":"测试通过"):"未通过");status.setTextColor(ok?GREEN:0xffffac91);
                detail.setText(message);raw.setText(log);
                self.setEnabled(true);select.setEnabled(true);copy.setEnabled(true);
            });
        });
    }
    @Override protected void onActivityResult(int request,int result,Intent data){
        super.onActivityResult(request,result,data);
        if(request==41 && result==RESULT_OK && data!=null && data.getData()!=null)run(data.getData());
    }
    @Override public void onDestroy(){pool.shutdown();super.onDestroy();}
}
