package org.swordintel.pixelprobe;

import android.app.Activity;
import android.os.Bundle;
import android.graphics.Typeface;
import android.view.ViewGroup;
import android.widget.ScrollView;
import android.widget.TextView;

public final class MainActivity extends Activity {
    private static native String runProbe();

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        TextView output = new TextView(this);
        output.setTypeface(Typeface.MONOSPACE);
        output.setTextIsSelectable(true);
        output.setText("Running NNAPI probe…");
        int pad = Math.round(24 * getResources().getDisplayMetrics().density);
        output.setPadding(pad, pad * 2, pad, pad);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(output, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        setContentView(scroll);
        new Thread(() -> {
            String report;
            try {
                System.loadLibrary("pixelprobe");
                report = runProbe();
            } catch (UnsatisfiedLinkError e) {
                report = "Could not load probe: " + e.getMessage();
            }
            String result = report;
            runOnUiThread(() -> output.setText(result));
        }, "nnapi-probe").start();
    }
}
