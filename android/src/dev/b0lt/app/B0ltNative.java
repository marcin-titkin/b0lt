package dev.b0lt.app;

import android.view.Surface;

public final class B0ltNative {
    static {
        System.loadLibrary("b0lt_jni");
    }

    public static native String probeUntrustedApp();
    public static native long renderFrame(Surface surface, int useElision, int frameIdx);
}
