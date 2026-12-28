// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
package org.thoughtcrime.player;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import java.io.File;
import java.util.ArrayDeque;

public final class PlaybackService extends Service {
    private static final String CHANNEL = "playback";
    private static final int NOTIFICATION = 1;
    private static volatile PlaybackService instance;
    private static final Object PLAYER_LOCK = new Object();
    private final ArrayDeque<String> commands = new ArrayDeque<>();
    private final Handler main = new Handler(Looper.getMainLooper());
    private boolean closed;
    private volatile boolean playing;
    private volatile String trackTitle = "Thoughtcrime";
    private int lastTrack = -2;
    private MediaSession session;
    private AudioManager audio;
    private AudioFocusRequest focus;
    private Thread worker;

    private final BroadcastReceiver unplug = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            if (AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals(intent.getAction()))
                enqueue("PAUSE");
        }
    };

    static void postFromNative(String command) {
        PlaybackService service = instance;
        if (service != null) {
            if ((command.equals("PLAY") || command.startsWith("PLAY\t") || command.equals("TOGGLE")) && !service.playing)
                service.main.post(() -> service.requestPlay(command));
            else service.enqueue(command);
        }
    }

    private void enqueue(String command) {
        synchronized (commands) {
            if (!closed) {
                commands.addLast(command);
                commands.notifyAll();
            }
        }
    }

    @Override public void onCreate() {
        super.onCreate();
        instance = this;
        audio = (AudioManager)getSystemService(AUDIO_SERVICE);
        AudioAttributes attrs = new AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_MEDIA)
            .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build();
        focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
            .setAudioAttributes(attrs)
            .setOnAudioFocusChangeListener(change -> {
                if (change == AudioManager.AUDIOFOCUS_LOSS ||
                    change == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT) enqueue("PAUSE");
            }, main).build();
        NotificationManager nm = getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel(
            CHANNEL, "Music playback", NotificationManager.IMPORTANCE_LOW));
        session = new MediaSession(this, "Thoughtcrime");
        session.setCallback(new MediaSession.Callback() {
            @Override public void onPlay() { requestPlay("PLAY"); }
            @Override public void onPause() { enqueue("PAUSE"); }
            @Override public void onSkipToNext() { enqueue("NEXT"); }
            @Override public void onSkipToPrevious() { enqueue("PREV"); }
            @Override public void onStop() { enqueue("STOP"); }
            @Override public void onSeekTo(long pos) { enqueue("SEEK\t" + Math.max(0, pos)); }
        }, main);
        session.setMetadata(new MediaMetadata.Builder()
            .putString(MediaMetadata.METADATA_KEY_TITLE, "Thoughtcrime").build());
        session.setActive(true);
        registerReceiver(unplug, new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY),
                         Context.RECEIVER_NOT_EXPORTED);
        worker = new Thread(this::runPlayer, "thoughtcrime-playback");
        worker.start();
    }

    private void requestPlay(String command) {
        if (audio.requestAudioFocus(focus) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED)
            enqueue(command);
    }

    private PendingIntent action(String command, int id) {
        Intent intent = new Intent(this, PlaybackService.class);
        intent.putExtra("command", command);
        return PendingIntent.getService(this, id, intent,
            PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }

    private Notification notification() {
        PendingIntent open = PendingIntent.getActivity(this, 0,
            new Intent(this, PlayerActivity.class),
            PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        return new Notification.Builder(this, CHANNEL)
            .setSmallIcon(android.R.drawable.ic_media_play)
            .setContentTitle(trackTitle).setContentText(playing ? "Playing" : "Paused")
            .setContentIntent(open).setOnlyAlertOnce(true).setOngoing(playing)
            .addAction(new Notification.Action.Builder(android.R.drawable.ic_media_previous,
                "Previous", action("PREV", 1)).build())
            .addAction(new Notification.Action.Builder(
                playing ? android.R.drawable.ic_media_pause : android.R.drawable.ic_media_play,
                playing ? "Pause" : "Play", action("TOGGLE", 2)).build())
            .addAction(new Notification.Action.Builder(android.R.drawable.ic_media_next,
                "Next", action("NEXT", 3)).build())
            .setStyle(new Notification.MediaStyle().setMediaSession(session.getSessionToken())
                .setShowActionsInCompactView(0, 1, 2)).build();
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        startForeground(NOTIFICATION, notification());
        String command = intent == null ? null : intent.getStringExtra("command");
        if (command != null) {
            if (command.equals("PLAY") || (command.equals("TOGGLE") && !playing))
                requestPlay(command);
            else enqueue(command);
        }
        return START_NOT_STICKY;
    }

    private void updateState(boolean isPlaying) {
        if (playing == isPlaying) return;
        playing = isPlaying;
        main.post(() -> {
            if (session == null) return;
            session.setPlaybackState(new PlaybackState.Builder()
                .setActions(PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE |
                    PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_SKIP_TO_NEXT |
                    PlaybackState.ACTION_SKIP_TO_PREVIOUS | PlaybackState.ACTION_STOP |
                    PlaybackState.ACTION_SEEK_TO)
                .setState(isPlaying ? PlaybackState.STATE_PLAYING : PlaybackState.STATE_PAUSED,
                          PlaybackState.PLAYBACK_POSITION_UNKNOWN, 1f).build());
            getSystemService(NotificationManager.class).notify(NOTIFICATION, notification());
            if (!isPlaying) audio.abandonAudioFocusRequest(focus);
        });
    }

    private void publishTrack() {
        int index = NativeCore.trackIndex();
        if (index == lastTrack) return;
        lastTrack = index;
        String title = new String(NativeCore.title(), java.nio.charset.StandardCharsets.UTF_8);
        trackTitle = title.isEmpty() ? "Thoughtcrime" : title;
        main.post(() -> {
            if (session == null) return;
            session.setMetadata(new MediaMetadata.Builder()
                .putString(MediaMetadata.METADATA_KEY_TITLE, trackTitle).build());
            getSystemService(NotificationManager.class).notify(NOTIFICATION, notification());
        });
    }

    private void runPlayer() {
        synchronized (PLAYER_LOCK) { runPlayerLocked(); }
    }

    private void runPlayerLocked() {
        AudioTrack output = null;
        boolean created = NativeCore.create(new File(getFilesDir(), "state").getAbsolutePath());
        try {
            if (!created) return;
            int rate = NativeCore.rate();
            int min = AudioTrack.getMinBufferSize(rate, AudioFormat.CHANNEL_OUT_STEREO,
                                                    AudioFormat.ENCODING_PCM_FLOAT);
            if (min <= 0) return;
            output = new AudioTrack.Builder()
                .setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA)
                    .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
                .setAudioFormat(new AudioFormat.Builder().setSampleRate(rate)
                    .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                    .setEncoding(AudioFormat.ENCODING_PCM_FLOAT).build())
                .setBufferSizeInBytes(Math.max(min, 8192))
                .setTransferMode(AudioTrack.MODE_STREAM).build();
            float[] samples = new float[2048];
            boolean active = false;
            while (true) {
                String command = null;
                synchronized (commands) {
                    while (!closed && commands.isEmpty() && !active) commands.wait();
                    if (closed) break;
                    if (!commands.isEmpty()) command = commands.removeFirst();
                }
                if (command != null) {
                    NativeCore.command(command);
                    publishTrack();
                    String status = NativeCore.status();
                    boolean now = status.startsWith("OK\tplaying\t");
                    if (now && !active) output.play();
                    if (!now && active) { output.pause(); output.flush(); }
                    active = now;
                    updateState(now);
                    if (!now) main.post(() -> audio.abandonAudioFocusRequest(focus));
                    if (command.equals("STOP")) main.post(() -> { if (!playing) stopSelf(); });
                }
                if (active) {
                    int frames = NativeCore.render(samples);
                    publishTrack();
                    if (frames == 0) {
                        active = false;
                        output.stop();
                        updateState(false);
                    } else {
                        int total = frames * 2, sent = 0;
                        while (sent < total) {
                            int n = output.write(samples, sent, total - sent, AudioTrack.WRITE_BLOCKING);
                            if (n <= 0) throw new IllegalStateException("Audio output failed");
                            sent += n;
                        }
                    }
                }
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        } catch (RuntimeException e) {
            android.util.Log.e("Thoughtcrime", "Playback failed", e);
        } finally {
            if (output != null) output.release();
            if (created) NativeCore.destroy();
            updateState(false);
        }
    }

    @Override public void onDestroy() {
        instance = null;
        synchronized (commands) { closed = true; commands.notifyAll(); }
        unregisterReceiver(unplug);
        audio.abandonAudioFocusRequest(focus);
        session.release();
        session = null;
        stopForeground(STOP_FOREGROUND_REMOVE);
        super.onDestroy();
    }

    @Override public IBinder onBind(Intent intent) { return null; }
}
