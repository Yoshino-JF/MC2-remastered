package local.retrodroid.lab;

import android.app.Activity;
import android.content.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.util.concurrent.atomic.AtomicBoolean;

public final class Preview extends Activity {
    static PreviewInput.Payload pending;
    static final AtomicBoolean busy=new AtomicBoolean();
    private static native byte[] transferSave(String dir,byte[] input);
    static String profile(Context context){
        return new java.io.File(context.getFilesDir(),"profiles/mc2-105").getAbsolutePath();
    }
    private static final int EXPORT=31, IMPORT=32;
    private void pick(int request){
        if(busy.get()){status.setText("请等待渲染结束。");return;}
        Intent i=new Intent(request==EXPORT?Intent.ACTION_CREATE_DOCUMENT:Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE).setType("application/octet-stream");
        if(request==EXPORT)i.putExtra(Intent.EXTRA_TITLE,"MC2-105.rds");
        try{startActivityForResult(i,request);}
        catch(ActivityNotFoundException ex){status.setText("未找到系统文件选择器。");}
    }
    @Override protected void onActivityResult(int request,int result,Intent intent){
        super.onActivityResult(request,result,intent);
        if(result!=RESULT_OK || intent==null || intent.getData()==null)return;
        android.net.Uri uri=intent.getData();
        if(request==EXPORT)transfer(uri,false);
        if(request==IMPORT)new android.app.AlertDialog.Builder(this)
            .setTitle("恢复原生战役存档？")
            .setMessage("仅导入自己导出的 MC2 1.0.5 存档。当前进度会进入历史备份，下一次启动生效。")
            .setNegativeButton("取消",null).setPositiveButton("恢复",(d,w)->transfer(uri,true)).show();
    }
    private void transfer(android.net.Uri uri,boolean restore){
        if(!busy.compareAndSet(false,true)){status.setText("请先退出游戏。");return;}
        status.setText(restore?"正在校验存档…":"正在导出存档…");
        new Thread(()->{
            String message;
            try{
                System.loadLibrary("retro_cpu");System.loadLibrary("retro_preview");
                if(restore){
                    java.io.ByteArrayOutputStream bytes=new java.io.ByteArrayOutputStream();
                    try(java.io.InputStream in=getContentResolver().openInputStream(uri)){
                        if(in==null)throw new java.io.IOException();
                        byte[] block=new byte[8192];
                        for(int n;(n=in.read(block))!=-1;){
                            if(bytes.size()+n>1048576)throw new java.io.IOException();
                            bytes.write(block,0,n);
                        }
                    }
                    if(bytes.size()==0 || transferSave(profile(this),bytes.toByteArray())==null)
                        throw new java.io.IOException();
                    message="存档已恢复，请启动游戏并选择「继续」。";
                }else{
                    byte[] bytes=transferSave(profile(this),null);
                    if(bytes==null)throw new java.io.IOException();
                    if(bytes.length==0)message="暂无原生存档。";
                    else{
                        try(java.io.OutputStream out=getContentResolver().openOutputStream(uri,"wt")){
                            if(out==null)throw new java.io.IOException();
                            out.write(bytes);
                        }
                        message="存档已导出。";
                    }
                }
            }catch(Exception|LinkageError e){
                message=restore?"恢复失败，请检查存档版本、完整性和可用空间。":"导出失败，请检查保存位置。";
            }finally{busy.set(false);}
            final String result=message;
            runOnUiThread(()->{if(!isDestroyed())status.setText(result);});
        },"RetroDroid-Profile").start();
    }
    private TextView status;
    static void copyLog(Context context,String report){
        if(report==null || report.isEmpty()){
            Toast.makeText(context,"暂无运行日志",Toast.LENGTH_SHORT).show();return;
        }
        context.getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("RetroDroid",report));
        if(Build.VERSION.SDK_INT<33)Toast.makeText(context,"日志已复制",Toast.LENGTH_SHORT).show();
    }
    private int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
    private Button action(String label,View.OnClickListener callback){
        Button b=new Button(this);b.setText(label);b.setTextColor(0xffc7efab);b.setTextSize(14);
        b.setBackgroundColor(0xff203529);b.setOnClickListener(callback);
        b.setPadding(dp(12),0,dp(12),0);
        return b;
    }
    @Override protected void onCreate(Bundle saved){
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        LinearLayout root=new LinearLayout(this);root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(0xff0b120f);
        root.setOnApplyWindowInsetsListener((v,i)->{
            v.setPadding(i.getSystemWindowInsetLeft(),i.getSystemWindowInsetTop(),
                i.getSystemWindowInsetRight(),i.getSystemWindowInsetBottom());return i;
        });
        root.setGravity(Gravity.CENTER);
        TextView title=new TextView(this);title.setText("战役存档");title.setTextColor(0xffe4f6db);title.setTextSize(21);
        root.addView(title);
        status=new TextView(this);status.setTextSize(14);status.setTextColor(0xffbbcab7);
        status.setText("可将原生战役进度导出为文件，或从备份恢复。");
        status.setPadding(dp(16),dp(12),dp(16),dp(20));root.addView(status);
        LinearLayout bar=new LinearLayout(this);
        bar.addView(action("导出存档",v->pick(EXPORT)));
        bar.addView(action("导入存档",v->pick(IMPORT)));
        bar.addView(action("返回启动器",v->finish()));
        root.addView(bar);setContentView(root);
    }
}
