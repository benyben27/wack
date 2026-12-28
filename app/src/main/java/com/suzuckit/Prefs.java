package com.suzuckit;

import android.content.ComponentName;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;

/** "run on boot" preference + receiver component enable/disable. Off by default. */
public class Prefs {
    private static final String PREFS = "app";
    private static final String KEY_BOOT = "boot_enabled";
    private static final String KEY_ADB = "adb_enabled";
    private static final String KEY_GENERIC = "generic_enabled";
    private static final String KEY_ROOTD = "rootd_enabled";
    private static final String KEY_NCM = "ncm_backport_enabled";
    private static final String KEY_ADB_KEY_URI = "adb_key_uri";
    private static final String KEY_FORCE_RENEG = "force_renegotiation_enabled";
    static final String KEY_POSTCMD = "post_root_cmd";

    public static boolean bootEnabled(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getBoolean(KEY_BOOT, false);
    }

    public static void setBootEnabled(Context c, boolean on) {
        c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit().putBoolean(KEY_BOOT, on).apply();
        // hard-enable/disable the receiver so the OS doesn't even wake us when off
        PackageManager pm = c.getPackageManager();
        ComponentName rcv = new ComponentName(c, BootReceiver.class);
        pm.setComponentEnabledSetting(rcv,
                on ? PackageManager.COMPONENT_ENABLED_STATE_ENABLED
                   : PackageManager.COMPONENT_ENABLED_STATE_DISABLED,
                PackageManager.DONT_KILL_APP);
    }

    /** Next-run policy only. Never infer current adbd state from this flag. */
    public static boolean adbEnabled(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getBoolean(KEY_ADB, false);
    }

    public static void setAdbEnabled(Context c, boolean on) {
        c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit().putBoolean(KEY_ADB, on).apply();
    }

    /** Optional ADB public-key document to authorize on the next root run. */
    public static String adbKeyUri(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getString(KEY_ADB_KEY_URI, "");
    }

    public static void setAdbKeyUri(Context c, String uri) {
        c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit().putString(KEY_ADB_KEY_URI, uri == null ? "" : uri).apply();
    }

    /** Generic USB handler. On by default; applies on next root run. */
    public static boolean genericEnabled(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getBoolean(KEY_GENERIC, true);
    }

    public static void setGenericEnabled(Context c, boolean on) {
        c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit().putBoolean(KEY_GENERIC, on).apply();
    }

    /** Generic 2.2 NCM exclusion. On by default; applies on next module load. */
    public static boolean ncmBackportEnabled(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getBoolean(KEY_NCM, true);
    }

    public static void setNcmBackportEnabled(Context c, boolean on) {
        c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit().putBoolean(KEY_NCM, on).apply();
    }

    /** Optional iPhone mode renegotiation. Off by default. */
    public static boolean forceRenegotiationEnabled(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getBoolean(KEY_FORCE_RENEG, false);
    }

    public static void setForceRenegotiationEnabled(Context c, boolean on) {
        c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit().putBoolean(KEY_FORCE_RENEG, on).apply();
    }

    /** Local root command daemon. Off by default; existing explicit choices are retained. */
    public static boolean rootdEnabled(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getBoolean(KEY_ROOTD, false);
    }

    public static void setRootdEnabled(Context c, boolean on) {
        c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit().putBoolean(KEY_ROOTD, on).apply();
    }

    public static String postRootCmd(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getString(KEY_POSTCMD, "");
    }

    public static void setPostRootCmd(Context c, String cmd) {
        c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit().putString(KEY_POSTCMD, cmd).apply();
    }
}
