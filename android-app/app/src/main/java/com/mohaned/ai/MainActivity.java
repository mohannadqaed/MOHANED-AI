package com.mohaned.ai;

import android.app.Activity;
import android.os.Bundle;
import android.graphics.Color;
import android.view.Gravity;
import android.widget.LinearLayout;
import android.widget.TextView;

public class MainActivity extends Activity {
    static { System.loadLibrary("mohaned-jni"); }
    private native String nativeStatus();

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        root.setPadding(28, 28, 28, 28);
        root.setBackgroundColor(Color.rgb(246, 249, 255));

        TextView title = new TextView(this);
        title.setText("MOHANED AI");
        title.setTextSize(30);
        title.setTextColor(Color.rgb(20, 75, 160));
        title.setGravity(Gravity.CENTER);
        title.setTypeface(null, 1);
        root.addView(title);

        TextView status = new TextView(this);
        status.setText(nativeStatus());
        status.setTextSize(16);
        status.setTextColor(Color.DKGRAY);
        status.setGravity(Gravity.CENTER);
        status.setPadding(0, 24, 0, 0);
        root.addView(status);
        setContentView(root);
    }
}
