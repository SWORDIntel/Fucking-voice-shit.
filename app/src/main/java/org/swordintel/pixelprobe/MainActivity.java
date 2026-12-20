package org.swordintel.pixelprobe;

import android.app.Activity;
import android.app.ActivityManager;
import android.os.Build;
import android.os.PowerManager;
import android.os.StatFs;
import java.util.Arrays;
import java.util.Locale;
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
            String result = inventory() + "\n" + report;
            runOnUiThread(() -> output.setText(result));
        }, "nnapi-probe").start();
    }
    private String inventory() {
        ActivityManager.MemoryInfo mem = new ActivityManager.MemoryInfo();
        getSystemService(ActivityManager.class).getMemoryInfo(mem);
        StatFs data = new StatFs(getFilesDir().getPath());
        PowerManager power = getSystemService(PowerManager.class);
        return String.format(Locale.ROOT,
                "%s (%s), Android %s / API %d, patch %s%nABIs: %s; logical CPUs available: %d%nRAM available/total: %.2f/%.2f GiB%nApp data free: %.2f GiB; thermal status: %d%n",
                Build.MODEL, Build.DEVICE, Build.VERSION.RELEASE, Build.VERSION.SDK_INT,
                Build.VERSION.SECURITY_PATCH, Arrays.toString(Build.SUPPORTED_ABIS),
                Runtime.getRuntime().availableProcessors(), gib(mem.availMem), gib(mem.totalMem),
                gib(data.getAvailableBytes()), power.getCurrentThermalStatus());
    }

    private static double gib(long bytes) { return bytes / 1073741824.0; }
}
