package com.suzuckit;

import android.app.Service;
import android.content.Intent;
import android.os.Handler;
import android.os.IBinder;
import android.os.PowerManager;
import android.util.Log;

public class BootService extends Service {
    private static final String TAG = "suZUCKIT";
    // Boot-loop protection comes from Guard's persistent latch, not a delay.
    private static final long WAKELOCK_MS = 5 * 60 * 1000;
    private static final long RESET_DELAY_MS = 2 * 60 * 1000;
    // Accessed only on the main looper, including the activity's toggle callback.
    private static BootService waiting;
    private final Handler handler = new Handler();
    private PowerManager.WakeLock wakeLock;
    private Process proc;
    private boolean scheduled;
    private volatile boolean rooted;
    private volatile boolean finished;

    private final Runnable resetAfterStableRun = new Runnable() { public void run() {
        if (!finished) return;
        if (Guard.reset(BootService.this)) BootStatus.success(BootService.this);
        else BootStatus.failure(BootService.this, "Could not clear the bootloop guard");
        stopSelf();
    }};

    private final Runnable dispatch = new Runnable() { public void run() {
        if (waiting != BootService.this) return;
        waiting = null;
        if (!Prefs.bootEnabled(BootService.this)) {
            stopSelf();
            return;
        }
        if (!Guard.beginAttempt(BootService.this)) {
            BootStatus.guardFailure(BootService.this);
            stopSelf();
            return;
        }
        proc = ExploitRunner.start(BootService.this, new ExploitRunner.Listener() {
            public void onLine(String line) { Log.i(TAG, line); }
            public void onRoot() { rooted = true; Log.i(TAG, "guard remains latched"); }
            public void onExit(int code) {
                Log.i(TAG, "exit=" + code);
                if (finished) return;
                finished = true;
                if (code == 0 && rooted) {
                    // The latch is removed only if this service survives two
                    // minutes without a crash, reboot or other interruption.
                    handler.postDelayed(resetAfterStableRun, RESET_DELAY_MS);
                } else {
                    BootStatus.failure(BootService.this,
                            getString(R.string.boot_run_failed, code, rooted));
                    stopSelf();
                }
            }
            public void onError(String msg) {
                Log.e(TAG, msg);
                if (finished) return;
                finished = true;
                BootStatus.failure(BootService.this, msg);
                stopSelf();
            }
        });
    }};

    static void cancelPending() {
        BootService s = waiting;
        if (s != null) {
            waiting = null;
            s.handler.removeCallbacks(s.dispatch);
            s.stopSelf();
        }
    }

    @Override public void onCreate() {
        super.onCreate();
        Locales.apply(this);
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        if (scheduled) return START_NOT_STICKY;
        if (!Prefs.bootEnabled(this)) {
            stopSelf();
            return START_NOT_STICKY;
        }
        if (!Guard.allowed(this)) {
            BootStatus.guardFailure(this);
            stopSelf();
            return START_NOT_STICKY;
        }
        scheduled = true;
        waiting = this;
        PowerManager pm = (PowerManager) getSystemService(POWER_SERVICE);
        wakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "suzuckit:boot");
        wakeLock.acquire(WAKELOCK_MS);
        handler.post(dispatch);
        return START_NOT_STICKY;
    }

    @Override public void onDestroy() {
        handler.removeCallbacks(dispatch);
        handler.removeCallbacks(resetAfterStableRun);
        if (waiting == this) waiting = null;
        if (wakeLock != null && wakeLock.isHeld()) wakeLock.release();
        if (proc != null) proc.destroy();
        super.onDestroy();
    }
    @Override public IBinder onBind(Intent intent) { return null; }
}
