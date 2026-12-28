// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
package org.thoughtcrime.player;

import org.libsdl.app.SDLActivity;

public final class WindowActivity extends SDLActivity {
    @Override protected String[] getLibraries() {
        return new String[] {"SDL2", "thoughtcrime_core", "thoughtcrime_ui"};
    }
    @Override protected String[] getArguments() {
        java.io.File state = new java.io.File(getFilesDir(), "state");
        try {
            String name = new String(java.nio.file.Files.readAllBytes(
                new java.io.File(state, "current").toPath()), java.nio.charset.StandardCharsets.UTF_8).trim();
            if (name.matches("library-[0-9]+\\.tclib"))
                return new String[] {"--size", "640x480", "--library",
                    new java.io.File(state, name).getAbsolutePath()};
        } catch (java.io.IOException ignored) { }
        return new String[] {"--size", "640x480"};
    }
    @Override protected String getMainSharedObject() {
        return getApplicationInfo().nativeLibraryDir + "/libthoughtcrime_ui.so";
    }
}
