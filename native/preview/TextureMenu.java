package local.retrodroid.lab;
import android.app.Activity;
import android.content.*;
import android.graphics.*;
import android.os.Bundle;
import android.view.*;
import android.widget.*;
import java.io.*;

public final class TextureMenu extends Activity {
    private static final boolean ECONOMY=false;
    private static final int PICK=51;
    private TextView label,status;
    private Switch toggle;
    private Button select;
    private static File file(Context c){return new File(c.getFilesDir(),TexturePack.FILE);}
    private static SharedPreferences settings(Context c){return c.getSharedPreferences("rd-textures",MODE_PRIVATE);}
    static String path(Context c){
        if(!settings(c).getBoolean("enabled",false))return "";
        File pack=file(c);
        if(ECONOMY && TexturePack.describe(pack).isEmpty())return "";
        return pack.getAbsolutePath();
    }
    static String summary(Context c){
        String info=TexturePack.describe(file(c));
        if(ECONOMY && path(c).isEmpty())return "自动增强";
        return info.isEmpty()?"原版":(path(c).isEmpty()?"已关闭":info);
    }
    private int dp(int v){return Math.round(v*getResources().getDisplayMetrics().density);}
    private TextView text(LinearLayout panel,String value,int size,int color){
        TextView t=new TextView(this);t.setText(value);t.setTextColor(color);t.setTextSize(size);
        t.setPadding(0,dp(5),0,dp(5));panel.addView(t);return t;
    }
    private void refresh(){
        String value=TexturePack.describe(file(this));
        label.setText(value.isEmpty()?(ECONOMY?"场景贴图自动增强":"当前使用原版材质"):"已导入  "+value);
        toggle.setEnabled(!value.isEmpty() && !Preview.busy.get());
        toggle.setChecked(!value.isEmpty() && !path(this).isEmpty());
        select.setEnabled(!Preview.busy.get());
    }
    @Override protected void onCreate(Bundle state){
        super.onCreate(state);
        ScrollView scroll=new ScrollView(this);
        scroll.setBackgroundColor(0xff0c1512);
        LinearLayout panel=new LinearLayout(this);panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(dp(32),dp(14),dp(32),dp(24));scroll.addView(panel);
        text(panel,"材质包",21,0xffdef5d3);
        label=text(panel,"",16,0xffbde493);
        toggle=new Switch(this);toggle.setText("启用外部材质    ");toggle.setTextColor(0xffe9f5e9);
        toggle.setOnCheckedChangeListener((v,on)->settings(this).edit().putBoolean("enabled",on).apply());
        panel.addView(toggle);
        if(ECONOMY)text(panel,"默认自动增强部分场景贴图。启用外部材质包后暂停自动增强。",14,0xffc1d1c8);
        text(panel,"选择一个 ZIP，根目录放以下一张或两张 8 位 RGB / RGBA PNG。每次导入替换整包，关闭后保留文件。",14,0xffc1d1c8);
        text(panel,"m16.png    2048² 或 4096²     ·     arms.png    1024² 或 2048²",14,0xffd0ebad);
        LinearLayout buttons=new LinearLayout(this);
        select=new Button(this);select.setText("导入 ZIP");
        select.setOnClickListener(v->{
            Intent pick=new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            try{startActivityForResult(pick,PICK);}catch(ActivityNotFoundException e){status.setText("未找到文件选择器");}
        });
        buttons.addView(select);
        Button back=new Button(this);back.setText("返回启动器");back.setOnClickListener(v->finish());buttons.addView(back);
        panel.addView(buttons);
        status=text(panel,"下次启动游戏生效。建议先试 2×，4× 需要更多显存。",14,0xffffd49c);
        refresh();setContentView(scroll);
    }
    @Override protected void onResume(){super.onResume();refresh();}
    private static void decode(InputStream input,int side,TexturePack.Rows dst)throws IOException{
        BitmapFactory.Options opts=new BitmapFactory.Options();
        opts.inScaled=false;opts.inPremultiplied=false;opts.inPreferredConfig=Bitmap.Config.ARGB_8888;
        Bitmap bitmap=BitmapFactory.decodeStream(input,null,opts);
        if(bitmap==null)throw new IOException("PNG 解码失败");
        try{
            if(bitmap.getWidth()!=side || bitmap.getHeight()!=side)throw new IOException("PNG 尺寸异常");
            int[] line=new int[side];
            for(int y=0;y<side;y++){bitmap.getPixels(line,0,side,0,y,side,1);dst.row(line);}
        }finally{bitmap.recycle();}
    }
    @Override protected void onActivityResult(int request,int result,Intent intent){
        super.onActivityResult(request,result,intent);
        if(request!=PICK || result!=RESULT_OK || intent==null || intent.getData()==null)return;
        if(!Preview.busy.compareAndSet(false,true)){status.setText("请先退出原生交互");return;}
        status.setText("正在校验和解码，请稍候…");refresh();
        new Thread(()->{
            String message;
            try(InputStream input=getContentResolver().openInputStream(intent.getData())){
                if(input==null)throw new IOException("无法读取文件");
                String name=TexturePack.install(getFilesDir().toPath(),input,TextureMenu::decode);
                settings(this).edit().putBoolean("enabled",true).apply();
                message="已启用 "+name+"。返回启动器，选择「启动游戏」。";
            }catch(Exception|OutOfMemoryError err){
                message="导入失败，原材质包保留。"+(err instanceof IOException?err.getMessage():"请检查文件、内存和可用空间。");
            }finally{Preview.busy.set(false);}
            final String msg=message;
            runOnUiThread(()->{if(!isDestroyed()){refresh();status.setText(msg);}});
        },"RetroDroid-Textures").start();
    }
}
