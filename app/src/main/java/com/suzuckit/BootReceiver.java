package com.suzuckit;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

public class BootReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context context, Intent intent) {
        Locales.apply(context);
        if (intent == null || !Intent.ACTION_BOOT_COMPLETED.equals(intent.getAction())) return;
        if (!Prefs.bootEnabled(context)) return;
        if (!Guard.allowed(context)) {
            BootStatus.guardFailure(context);
            return;
        }
        context.startService(new Intent(context, BootService.class));
    }
}
