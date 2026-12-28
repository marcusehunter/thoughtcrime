// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
package org.thoughtcrime.player;

final class NativeCore {
    static { System.loadLibrary("thoughtcrime_core"); }
    private NativeCore() {}
    static native boolean create(String stateDir);
    static native void destroy();
    static native String command(String command);
    static native String status();
    static native int render(float[] output);
    static native int rate();
    static native int trackIndex();
    static native byte[] title();
    static synchronized native String scan(String musicDir, String stateDir);
}
