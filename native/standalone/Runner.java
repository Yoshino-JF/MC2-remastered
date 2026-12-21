package local.mc2.runner;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import local.retrodroid.lab.LiveMenu;

// Preserve the launcher component used by earlier installs without loading a WebView.
public final class Runner extends Activity {
    @Override protected void onCreate(Bundle state){
        super.onCreate(state);
        if(isTaskRoot())startActivity(new Intent(this,LiveMenu.class));
        finish();
    }
}
