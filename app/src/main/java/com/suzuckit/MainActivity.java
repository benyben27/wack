package com.suzuckit;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.provider.Settings;
import android.text.Editable;
import android.view.View;
import android.widget.PopupMenu;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

public class MainActivity extends Activity implements ExploitRunner.Listener {
    private static final int LOG_LIMIT = 32768;
    private static final int REQUEST_ADB_KEY = 7317;
    private final Handler ui = new Handler();
    private TextView log, status, runResult;
    private View warningBox;
    private ScrollView logScroll;
    private ImageView bootStatusChip;
    private Button adbSettings, apply, selectAdbKey, languageButton;
    private Switch generic, boot, adb, rootd, ncm, forceReneg;
    private boolean running;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        setTheme(R.style.SuzuckitScreen);
        Locales.apply(this);
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);
        log = findViewById(R.id.log);
        log.setText("", TextView.BufferType.EDITABLE);
        status = findViewById(R.id.status);
        runResult = findViewById(R.id.runResult);
        logScroll = findViewById(R.id.logScroll);
        bootStatusChip = findViewById(R.id.bootStatusChip);
        warningBox = findViewById(R.id.warningBox);
        apply = findViewById(R.id.btnExploit);
        boot = findViewById(R.id.toggleBoot);
        generic = findViewById(R.id.toggleGeneric);
        adb = findViewById(R.id.toggleAdb);
        rootd = findViewById(R.id.toggleRootd);
        ncm = findViewById(R.id.toggleNcmBackport);
        forceReneg = findViewById(R.id.toggleForceReneg);
        adbSettings = findViewById(R.id.adbSettings);
        selectAdbKey = findViewById(R.id.btnSelectAdbKey);
        languageButton = findViewById(R.id.languageButton);
        languageButton.setOnClickListener(v -> showLanguageMenu());
        syncPreferences();

        boot.setOnClickListener(v -> {
            if (!boot.isChecked()) BootService.cancelPending();
            Prefs.setBootEnabled(this, boot.isChecked());
            log("Boot autorun " + (boot.isChecked() ? "enabled" : "disabled"));
        });
        generic.setOnClickListener(v -> {
            Prefs.setGenericEnabled(this, generic.isChecked());
            ncm.setEnabled(generic.isChecked() && !running);
            forceReneg.setEnabled(generic.isChecked() && ncm.isChecked() && !running);
        });
        adb.setOnClickListener(v -> Prefs.setAdbEnabled(this, adb.isChecked()));
        selectAdbKey.setOnClickListener(v -> selectAdbKey());
        rootd.setOnClickListener(v -> Prefs.setRootdEnabled(this, rootd.isChecked()));
        ncm.setOnClickListener(v -> {
            Prefs.setNcmBackportEnabled(this, ncm.isChecked());
            forceReneg.setEnabled(generic.isChecked() && ncm.isChecked() && !running);
        });
        forceReneg.setOnClickListener(v ->
                Prefs.setForceRenegotiationEnabled(this, forceReneg.isChecked()));
        adbSettings.setOnClickListener(v -> {
            try {
                startActivity(new Intent(Settings.ACTION_APPLICATION_DEVELOPMENT_SETTINGS));
            } catch (ActivityNotFoundException | SecurityException e) {
                log("Developer Options is unavailable on this build. No ADB setting changed.");
            }
        });

        View advanced = findViewById(R.id.advancedOptions);
        Button advancedButton = findViewById(R.id.advancedButton);
        advancedButton.setText(getString(R.string.show_advanced) + " ▼");
        advancedButton.setOnClickListener(v -> {
            boolean show = advanced.getVisibility() != View.VISIBLE;
            advanced.setVisibility(show ? View.VISIBLE : View.GONE);
            advancedButton.setText(getString(show ? R.string.hide_advanced : R.string.show_advanced)
                    + (show ? " ▲" : " ▼"));
        });
        findViewById(R.id.btnResetGuard).setOnClickListener(v -> rearmGuard());
        apply.setOnClickListener(v -> runExploit());
    }

    @Override
    protected void onResume() {
        super.onResume();
        syncPreferences();
        int value = Settings.Global.getInt(getContentResolver(), Settings.Global.ADB_ENABLED, -1);
        adbSettings.setText(getString(R.string.adb_current, value == 1 ? "ON" : value == 0 ? "OFF" : "unknown"));
        refreshGuardUi();
        refreshBootStatus();
        refreshAdbKeyButton();
    }

    private void refreshAdbKeyButton() {
        selectAdbKey.setText(Prefs.adbKeyUri(this).isEmpty()
                ? R.string.select_adb_key : R.string.adb_key_selected);
    }

    private void refreshBootStatus() {
        int state = BootStatus.state(this);
        bootStatusChip.setVisibility(state == BootStatus.NONE ? View.GONE : View.VISIBLE);
        if (state == BootStatus.SUCCESS) {
            bootStatusChip.setImageResource(R.drawable.wack_chip_check);
            bootStatusChip.setContentDescription(getString(R.string.boot_status_success));
        } else if (state == BootStatus.FAILURE) {
            bootStatusChip.setImageResource(R.drawable.wack_chip_x);
            bootStatusChip.setContentDescription(getString(R.string.boot_status_failure, BootStatus.error(this)));
        }
    }

    private void syncPreferences() {
        boot.setChecked(Prefs.bootEnabled(this));
        generic.setChecked(Prefs.genericEnabled(this));
        adb.setChecked(Prefs.adbEnabled(this));
        rootd.setChecked(Prefs.rootdEnabled(this));
        ncm.setChecked(Prefs.ncmBackportEnabled(this));
        forceReneg.setChecked(Prefs.forceRenegotiationEnabled(this));
    }

    private void rearmGuard() {
        if (running) return;
        boolean ok = Guard.reset(this);
        refreshGuardUi();
        log(ok ? "Guard manually re-armed" : "Could not save reset; guard still latched");
    }

    private void refreshGuardUi() {
        boolean latched = Guard.tripped(this);
        boolean veto = Guard.killswitchPresent();
        String text = getString(running ? R.string.guard_running
                : latched ? R.string.guard_latched : R.string.guard_armed);
        if (veto) text += "\n" + getString(R.string.guard_veto);
        status.setText(text);
        status.setTextColor(getResources().getColor(latched || veto ? R.color.amber : R.color.mint));
        warningBox.setVisibility(latched && !running ? View.VISIBLE : View.GONE);
        apply.setText(running ? R.string.run_in_progress : R.string.run_exploit);
        // Guard.beginAttempt remains authoritative, including if the external veto changes.
        apply.setEnabled(!running && !latched);
        apply.setAlpha(apply.isEnabled() ? 1f : 0.45f);
        generic.setEnabled(!running);
        adb.setEnabled(!running);
        rootd.setEnabled(!running);
        ncm.setEnabled(Prefs.genericEnabled(this) && !running);
        forceReneg.setEnabled(Prefs.genericEnabled(this)
                && Prefs.ncmBackportEnabled(this) && !running);
        selectAdbKey.setEnabled(!running);
    }

    private void showLanguageMenu() {
        PopupMenu menu = new PopupMenu(this, languageButton);
        menu.getMenu().add(0, 1, 0, R.string.language_english);
        menu.getMenu().add(0, 2, 0, R.string.language_hebrew);
        menu.getMenu().add(0, 3, 0, R.string.language_russian);
        menu.setOnMenuItemClickListener(item -> {
            String code = item.getItemId() == 2 ? "he" : item.getItemId() == 3 ? "ru" : "en";
            Locales.setLanguage(this, code);
            recreate();
            return true;
        });
        menu.show();
    }

    private void selectAdbKey() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.setType("*/*");
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        try {
            startActivityForResult(intent, REQUEST_ADB_KEY);
        } catch (ActivityNotFoundException e) {
            log("No document picker is available for the ADB public key");
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQUEST_ADB_KEY || resultCode != RESULT_OK || data == null) return;
        android.net.Uri uri = data.getData();
        if (uri == null) return;
        try {
            getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            log("Could not retain access to the selected public key");
            return;
        }
        Prefs.setAdbKeyUri(this, uri.toString());
        refreshAdbKeyButton();
        log("ADB public key selected; it will be authorized on the next apply");
    }

    private void runExploit() {
        if (running) return;
        if (!Guard.beginAttempt(this)) {
            runResult.setText(R.string.result_blocked);
            log("Guard blocked the run (latched or external veto)");
            refreshGuardUi();
            return;
        }
        running = true;
        runResult.setText(R.string.result_running);
        refreshGuardUi();
        ExploitRunner.start(this, this);
    }

    private void log(final String line) {
        ui.post(() -> {
            boolean follow = !logScroll.canScrollVertically(1);
            Editable text = log.getEditableText();
            text.append(line).append('\n');
            int trim = text.length() - LOG_LIMIT;
            if (trim > 0) {
                while (trim < text.length() && text.charAt(trim) != '\n') trim++;
                text.delete(0, Math.min(trim + 1, text.length()));
            }
            if (follow) logScroll.post(() ->
                    logScroll.scrollTo(0, Math.max(0, log.getBottom() - logScroll.getHeight())));
        });
    }

    // Runner callbacks report observations only. They never re-arm the guard.
    @Override public void onLine(String line) { log(line); }

    @Override public void onRoot() {
        ui.post(() -> runResult.setText(R.string.result_root));
        log("Root confirmed (uid=0); guard still latched");
    }

    @Override public void onExit(final int code) {
        log(code == 0 ? "== runner finished ==" : "== runner FAILED: exit " + code + " ==");
        ui.post(() -> {
            running = false;
            runResult.setText(code == 0 ? getString(R.string.result_complete)
                    : getString(R.string.result_failed, code));
            refreshGuardUi();
        });
    }

    @Override public void onError(String msg) {
        log("Error: " + msg);
        onExit(-1);
    }
}
