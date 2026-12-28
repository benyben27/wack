package com.suzuckit;

import android.content.Context;
import android.content.res.Configuration;
import android.content.res.Resources;

import java.util.Locale;

/** User-selected app language, independent of the head unit's system locale. */
final class Locales {
    private static final String PREFS = "app";
    private static final String KEY_LANGUAGE = "language";
    private static final String[] CODES = {"en", "he", "ru"};

    private Locales() { }

    static String current(Context context) {
        String saved = context.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getString(KEY_LANGUAGE, "");
        if (!saved.isEmpty()) return saved;
        String system = Locale.getDefault().getLanguage();
        for (String code : CODES) if (code.equals(system)) return code;
        return "en";
    }

    static void setLanguage(Context context, String code) {
        context.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit().putString(KEY_LANGUAGE, code).apply();
        apply(context);
    }

    static void apply(Context context) {
        Locale locale = new Locale(current(context));
        Locale.setDefault(locale);
        Resources resources = context.getResources();
        Configuration configuration = new Configuration(resources.getConfiguration());
        configuration.setLocale(locale);
        configuration.setLayoutDirection(locale);
        resources.updateConfiguration(configuration, resources.getDisplayMetrics());
    }
}
