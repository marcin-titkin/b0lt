package dev.b0lt.app;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.atomic.AtomicBoolean;

public class MainActivity extends Activity implements SurfaceHolder.Callback {
    private static final String TAG = "b0lt";

    private final AtomicBoolean running = new AtomicBoolean(false);
    private final AtomicBoolean useElision = new AtomicBoolean(true);
    private final CountDownLatch probeDone = new CountDownLatch(1);
    private Thread renderThread;
    private TextView hudView;
    private TextView probeView;
    private Button toggleBtn;
    private String probeReport = "Running untrusted_app probe...";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.parseColor("#0B0F14"));
        root.setPadding(36, 96, 36, 48);
        root.setGravity(Gravity.CENTER_HORIZONTAL);

        TextView title = new TextView(this);
        title.setText("b0lt — Windows .exe AOT + DAC (Android 16)");
        title.setTextColor(Color.parseColor("#E6EDF3"));
        title.setTextSize(17f);
        title.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        title.setPadding(0, 0, 0, 24);
        root.addView(title);

        SurfaceView surfaceView = new SurfaceView(this);
        int side = Math.min(getResources().getDisplayMetrics().widthPixels - 72, 860);
        LinearLayout.LayoutParams svParams = new LinearLayout.LayoutParams(side, side);
        svParams.bottomMargin = 24;
        surfaceView.setLayoutParams(svParams);
        surfaceView.getHolder().addCallback(this);
        root.addView(surfaceView);

        hudView = new TextView(this);
        hudView.setTextColor(Color.parseColor("#3FB950"));
        hudView.setTextSize(14f);
        hudView.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        hudView.setText("DAC Surface: waiting...");
        hudView.setPadding(0, 0, 0, 16);
        root.addView(hudView);

        toggleBtn = new Button(this);
        toggleBtn.setText("Mode: Safe TSO Elision (Tap to toggle)");
        toggleBtn.setOnClickListener(v -> {
            boolean next = !useElision.get();
            useElision.set(next);
            toggleBtn.setText(next
                    ? "Mode: Safe TSO Elision (Tap to toggle)"
                    : "Mode: Full TSO LRCPC2 (Tap to toggle)");
        });
        root.addView(toggleBtn);

        probeView = new TextView(this);
        probeView.setTextColor(Color.parseColor("#C9D1D9"));
        probeView.setTextSize(12f);
        probeView.setTypeface(Typeface.MONOSPACE);
        probeView.setPadding(0, 24, 0, 0);
        probeView.setText(probeReport);
        root.addView(probeView);

        setContentView(root);

        new Thread(() -> {
            try {
                String res = B0ltNative.probeUntrustedApp();
                probeReport = res;
                Log.i(TAG, "=== UNTRUSTED_APP PROBE ===\n" + res);
                runOnUiThread(() -> probeView.setText(res));
            } finally {
                probeDone.countDown();
            }
        }, "b0lt-probe").start();
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        running.set(true);
        final Surface surface = holder.getSurface();
        renderThread = new Thread(() -> {
            try {
                probeDone.await();
            } catch (InterruptedException ignored) {
                return;
            }
            int frame = 0;
            long accUs = 0;
            int samples = 0;
            while (running.get()) {
                boolean elided = useElision.get();
                long us = B0ltNative.renderFrame(surface, elided ? 1 : 0, frame++);
                if (us > 0) {
                    accUs += us;
                    samples++;
                }
                if (samples >= 30) {
                    long avgUs = accUs / samples;
                    long fps = avgUs > 0 ? (1000000L / avgUs) : 0;
                    final String line = String.format(
                            "DAC Live: %s | frame=%d | avg=%d us (~%d FPS)",
                            elided ? "SAFE-ELIDED" : "FULL-TSO", frame, avgUs, fps);
                    if (frame == 30) {
                        Log.i(TAG, line);
                    }
                    runOnUiThread(() -> hudView.setText(line));
                    accUs = 0;
                    samples = 0;
                }
            }
        }, "b0lt-dac-render");
        renderThread.start();
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {}

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        running.set(false);
        if (renderThread != null) {
            try {
                renderThread.join(500);
            } catch (InterruptedException ignored) {}
            renderThread = null;
        }
    }
}
