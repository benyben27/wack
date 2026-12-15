package com.suzuckit;

import android.app.Notification;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;

/** Persistent result of the latest automatic boot run. */
final class BootStatus {
    static final int NONE = 0;
    static final int SUCCESS = 1;
    static final int FAILURE = 2;
    private static final String PREFS = "boot_status";
    private static final String KEY_STATE = "state";
    private static final String KEY_ERROR = "error";
    private static final int NOTIFICATION_ID = 7127;

    private BootStatus() { }

    static int state(Context context) {
        return prefs(context).getInt(KEY_STATE, NONE);
    }

    static String error(Context context) {
        return prefs(context).getString(KEY_ERROR, "");
    }

    static void success(Context context) {
        prefs(context).edit().putInt(KEY_STATE, SUCCESS).putString(KEY_ERROR, "").apply();
        NotificationManager nm = (NotificationManager) context.getSystemService(Context.NOTIFICATION_SERVICE);
        nm.cancel(NOTIFICATION_ID);
    }

    static void failure(Context context, String message) {
        prefs(context).edit().putInt(KEY_STATE, FAILURE).putString(KEY_ERROR, message).apply();
        Intent open = new Intent(context, MainActivity.class);
        PendingIntent content = PendingIntent.getActivity(context, 0, open, PendingIntent.FLAG_UPDATE_CURRENT);
        Notification notification = new Notification.Builder(context)
                .setSmallIcon(R.drawable.wack_chip_x)
                .setContentTitle(context.getString(R.string.boot_failure_title))
                .setContentText(message)
                .setStyle(new Notification.BigTextStyle().bigText(message))
                .setContentIntent(content)
                .setAutoCancel(true)
                .build();
        NotificationManager nm = (NotificationManager) context.getSystemService(Context.NOTIFICATION_SERVICE);
        nm.notify(NOTIFICATION_ID, notification);
    }

    static void guardFailure(Context context) {
        failure(context, context.getString(Guard.tripped(context)
                ? R.string.boot_blocked_guard : R.string.boot_blocked_killswitch));
    }

    private static SharedPreferences prefs(Context context) {
        return context.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }
}
