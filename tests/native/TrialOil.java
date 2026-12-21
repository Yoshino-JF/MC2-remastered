package local.retrodroid.lab;

import android.app.Activity;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.View;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.security.MessageDigest;

// Only part of the private window build. The host supplies exactly one known
// test checkpoint at launch. Never accept an arbitrary path or an existing slot.
final class TrialOil {
    static boolean prepare(Activity a){
        String hex=a.getIntent().getStringExtra("oilSeed");
        if(hex==null)return true;
        if(!hex.matches("[0-9a-f]{1728}"))return false;
        try{
            byte[] raw=new byte[864];
            for(int i=0;i<raw.length;i++)raw[i]=(byte)Integer.parseInt(hex.substring(i*2,i*2+2),16);
            StringBuilder sum=new StringBuilder();
            for(byte b:MessageDigest.getInstance("SHA-256").digest(raw))
                sum.append(Integer.toHexString((b&255)+256).substring(1));
            if(!sum.toString().equals("28382e41c1dd21ec76f63df8c50051c1fa4925ab8631bcf8e56fa21003947c6a"))return false;
            Path path=Path.of(Preview.profile(a));
            if(!path.getParent().equals(a.getCacheDir().toPath()) ||
               !path.getFileName().toString().matches("rd-window-[0-9a-f]{32}"))return false;
            Files.createDirectory(path);
            Files.write(path.resolve("slot1"),raw,StandardOpenOption.CREATE_NEW);
            return true;
        }catch(Exception failure){return false;}
    }

    private int start=-1;
    private long down;
    void frame(Activity owner,View v,int completed,String status){
        if(start<0){
            if(completed<3990 || !status.contains("preset=3 combat=1 "))return;
            start=completed;
        }
        int tick=completed-start;
        switch(tick){
            case 0: send(owner,v,0,140,340);break;
            case 4: send(owner,v,2,140,215);break;
            case 10:send(owner,v,261,140,215,642,345);break;
            case 22:send(owner,v,2,178,260,642,345);break;
            case 32:send(owner,v,262,178,260,642,345);break;
            case 40:send(owner,v,1,178,260);break;
            case 160:case 340:send(owner,v,0,735,415);break;
            case 168:case 348:send(owner,v,1,735,415);break;
            case 510:send(owner,v,0,140,340);break;
            case 515:send(owner,v,261,140,340,510,218);break;
            case 526:send(owner,v,517,140,340,510,218,749,25);break;
            case 530:send(owner,v,2,140,340,510,218,702,25);break;
            case 535:send(owner,v,2,140,340,510,218,640,25);break;
            case 538:send(owner,v,518,140,340,510,218,640,25);break;
            case 560:send(owner,v,262,140,340,510,218);break;
            case 565:send(owner,v,1,140,340);break;
            // Start in the old fire area, just outside both new controls.
            case 750:send(owner,v,0,780,338);break;
            case 756:send(owner,v,2,742,338);break;
            case 762:send(owner,v,2,685,338);break;
            case 768:send(owner,v,1,685,338);break;
        }
    }
    private void send(Activity owner,View v,int action,int... points){
        owner.runOnUiThread(()->{
            if(!owner.hasWindowFocus() || !v.isShown())return;
            int n=points.length/2;
            long now=SystemClock.uptimeMillis();
            if(action==MotionEvent.ACTION_DOWN)down=now;
            MotionEvent.PointerProperties[] ids=new MotionEvent.PointerProperties[n];
            MotionEvent.PointerCoords[] pos=new MotionEvent.PointerCoords[n];
            for(int i=0;i<n;i++){
                ids[i]=new MotionEvent.PointerProperties();
                ids[i].id=2+3*i;ids[i].toolType=MotionEvent.TOOL_TYPE_FINGER;
                pos[i]=new MotionEvent.PointerCoords();
                pos[i].pressure=1;pos[i].size=1;
                pos[i].x=(points[2*i]+.5f)*v.getWidth()/800;
                pos[i].y=(points[2*i+1]+.5f)*v.getHeight()/480;
            }
            MotionEvent ev=MotionEvent.obtain(down,now,action,n,ids,pos,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0);
            try{v.dispatchTouchEvent(ev);}finally{ev.recycle();}
        });
    }
}
