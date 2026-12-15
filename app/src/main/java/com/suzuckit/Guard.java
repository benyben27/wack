package com.suzuckit;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Environment;
import java.io.File;

/** A run consumes one manual arm. Only an explicit UI reset arms the next run. */
public class Guard {
    // Also recognize failures recorded by earlier installations.
    private static final String PREFS = "guard", KEY_FAILS = "fails";
    private static boolean storageError;

    public static synchronized boolean tripped(Context c) {
        return storageError || prefs(c).getInt(KEY_FAILS, 0) != 0;
    }

    public static boolean killswitchPresent() {
        try {
            if (!Environment.MEDIA_MOUNTED.equals(Environment.getExternalStorageState())
                    && !Environment.MEDIA_MOUNTED_READ_ONLY.equals(Environment.getExternalStorageState())) return true;
            File ext = Environment.getExternalStorageDirectory();
            return ext == null || !ext.canRead() || new File(ext, "noroot").exists()
                    || new File("/sdcard/noroot").exists();
        } catch (SecurityException e) {
            return true;
        }
    }

    public static boolean allowed(Context c) {
        return !tripped(c) && !killswitchPresent();
    }

    static synchronized boolean beginAttempt(Context c) {
        if (!allowed(c)) return false;
        storageError = !prefs(c).edit().putInt(KEY_FAILS, 1).commit();
        return !storageError;
    }

    public static synchronized boolean reset(Context c) {
        storageError = !prefs(c).edit().putInt(KEY_FAILS, 0).commit();
        return !storageError;
    }

    private static SharedPreferences prefs(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }
}
