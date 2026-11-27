package io.github.wszqkzqk.pvzportable;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.os.Build;
import android.os.IBinder;

import java.util.Locale;

/** Keeps the existing game process eligible to service its room socket. */
public final class OnlineKeepAliveService extends Service {
    private static final String CHANNEL = "online-room";
    private static final int NOTIFICATION_ID = 202;

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        boolean chinese = Locale.getDefault().getLanguage().equals("zh");
        String title = chinese ? "联机房间保持连接" : "Multiplayer room connected";
        String text = chinese ? "点此返回游戏。离开房间后自动停止。" : "Tap to return. Stops when you leave the room.";
        Intent game = new Intent(this, PvZPortableActivity.class);
        game.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        PendingIntent open = PendingIntent.getActivity(this, 0, game,
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);

        Notification.Builder notification;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            NotificationManager manager = getSystemService(NotificationManager.class);
            manager.createNotificationChannel(new NotificationChannel(CHANNEL, title, NotificationManager.IMPORTANCE_LOW));
            notification = new Notification.Builder(this, CHANNEL);
        } else {
            notification = new Notification.Builder(this);
        }
        startForeground(NOTIFICATION_ID, notification.setSmallIcon(android.R.drawable.stat_sys_upload_done)
                .setContentTitle(title).setContentText(text).setContentIntent(open)
                .setOngoing(true).setShowWhen(false).build());
        return START_NOT_STICKY;
    }

    @Override public IBinder onBind(Intent intent) { return null; }
}
