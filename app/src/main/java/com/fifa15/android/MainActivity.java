package com.fifa15.android;

import android.app.Activity;
import android.os.Bundle;
import android.widget.TextView;
import android.graphics.Color;
import android.view.Gravity;

public class MainActivity extends Activity {

    static {
        System.loadLibrary("fifa15");
    }

    public native String stringFromJNI();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        TextView screen = new TextView(this);

        screen.setText(
            "FIFA 15\n\n" +
            "ANDROID EDITION\n\n" +
            stringFromJNI() +
            "\n\nProjeto em desenvolvimento"
        );

        screen.setTextSize(22);
        screen.setTextColor(Color.WHITE);
        screen.setBackgroundColor(Color.rgb(15, 35, 25));
        screen.setGravity(Gravity.CENTER);

        setContentView(screen);
    }
}
