// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
package org.thoughtcrime.player;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.Locale;
import java.util.UUID;

public final class PlayerActivity extends Activity {
    private TextView status;
    private LinearLayout layout;
    private static final int PICK_AUDIO = 1;

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        status = new TextView(this);
        status.setText("Thoughtcrime");
        layout.addView(status);
        addButton("Import audio", () -> {
            Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            pick.setType("audio/*");
            pick.addCategory(Intent.CATEGORY_OPENABLE);
            pick.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            startActivityForResult(pick, PICK_AUDIO);
        });
        addButton("Play / pause", () -> send("TOGGLE"));
        addButton("Previous", () -> send("PREV"));
        addButton("Next", () -> send("NEXT"));
        addButton("Stop", () -> send("STOP"));
        addButton("Open player window", () -> {
            send("STATUS");
            startActivity(new Intent(this, WindowActivity.class));
        });
        setContentView(layout);
    }

    private void addButton(String label, Runnable action) {
        Button button = new Button(this);
        button.setText(label);
        button.setOnClickListener(v -> action.run());
        layout.addView(button);
    }

    private void send(String command) {
        Intent intent = new Intent(this, PlaybackService.class);
        intent.putExtra("command", command);
        startForegroundService(intent);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK_AUDIO || result != RESULT_OK || data == null) return;
        java.util.ArrayList<Uri> uris = new java.util.ArrayList<>();
        if (data.getClipData() != null) {
            for (int i = 0; i < data.getClipData().getItemCount(); i++)
                uris.add(data.getClipData().getItemAt(i).getUri());
        } else if (data.getData() != null) uris.add(data.getData());
        status.setText("Importing selected audio…");
        new Thread(() -> {
            int imported = 0;
            File dir = new File(getFilesDir(), "music");
            if (!dir.isDirectory() && !dir.mkdirs()) {
                runOnUiThread(() -> status.setText("Cannot create music directory"));
                return;
            }
            for (Uri uri : uris) {
                String name = "";
                try (Cursor cursor = getContentResolver().query(uri,
                        new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
                    if (cursor != null && cursor.moveToFirst()) name = cursor.getString(0);
                } catch (RuntimeException ignored) { }
                int dot = name == null ? -1 : name.lastIndexOf('.');
                String ext = dot < 0 ? "" : name.substring(dot + 1).toLowerCase(Locale.ROOT);
                if (!ext.matches("flac|mp3|ogg|opus|wav")) continue;
                File tmp = new File(dir, UUID.randomUUID().toString() + ".tmp");
                File dest = new File(dir, UUID.randomUUID().toString() + "." + ext);
                try (InputStream in = getContentResolver().openInputStream(uri);
                     FileOutputStream out = new FileOutputStream(tmp)) {
                    if (in == null) throw new java.io.IOException("No input");
                    byte[] buf = new byte[65536];
                    int n;
                    while ((n = in.read(buf)) != -1) out.write(buf, 0, n);
                } catch (Exception e) {
                    tmp.delete();
                    continue;
                }
                if (tmp.renameTo(dest)) imported++;
                else tmp.delete();
            }
            File state = new File(getFilesDir(), "state");
            String resultText = NativeCore.scan(dir.getAbsolutePath(), state.getAbsolutePath());
            int count = imported;
            runOnUiThread(() -> status.setText("Imported " + count + " files. " + resultText));
            PlaybackService.postFromNative("RELOAD");
        }, "music-import").start();
    }
}
