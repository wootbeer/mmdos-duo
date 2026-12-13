package io.github.mmdosduo;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.CompoundButton;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

/* The app's start: descore's launcher (wootbeer/gsrandroid, DescoreLauncherActivity, by the same
 * author; GPLv3, see android/README.md), for our two games. Without game data it asks for the
 * folder that holds it (the system's folder picker), copies the games it finds there (GameData)
 * and shows each game with a Play button; "Add More Game Data" picks again, and "Start my last game
 * straight away" skips this screen next time. Play starts MainActivity (SDL, platform/main.c) with
 * the game's id as its argument, so the game starts at once; quitting the game goes to the game
 * list, where "Game data..." comes back here.
 *
 * It finishes itself when the game starts, so the game is what is left in the recent apps. Opened
 * from the home screen while the game runs, it brings the game back instead. */
public class LauncherActivity extends Activity {
    private static final String TAG = "mmdos-duo";
    private static final int REQ_PICK_FOLDER = 4242, REQ_SAVE_LOG = 4243;
    /* show this screen even with "start my last game straight away" on (from the game list) */
    static final String EXTRA_SHOW_PICKER = "show_picker";
    private static final String PREFS = "mmdos-duo", PREF_TREE = "gameFolder", PREF_LAST = "lastGame", PREF_AUTO = "autoLast";

    /* what the last copy did, for the game list (MainActivity takes it) */
    static volatile String lastStatus;

    private float sizeBias;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setImmersive();
        DisplayMetrics m = getResources().getDisplayMetrics();
        sizeBias = (float) Math.min(Math.max((m.widthPixels / m.xdpi + m.heightPixels / m.ydpi) / 5.5f, 1), 1.4);

        boolean showPicker = getIntent().getBooleanExtra(EXTRA_SHOW_PICKER, false);
        if (MainActivity.running && !showPicker) {      /* the game runs: back to it */
            startActivity(new Intent(this, MainActivity.class));
            finish();
            return;
        }
        if (savedInstanceState == null && !showPicker && launchLast()) return;
        if (GameData.anyReady(this)) showGames(null);
        else showPicker(null);
    }

    /* "start my last game straight away" */
    private boolean launchLast() {
        SharedPreferences p = getSharedPreferences(PREFS, MODE_PRIVATE);
        if (!p.getBoolean(PREF_AUTO, false)) return false;
        String last = p.getString(PREF_LAST, null);
        for (String[] g : GameData.GAMES)
            if (g[0].equals(last) && GameData.ready(this, g)) { play(g); return true; }
        return false;
    }

    private void play(String[] game) {
        getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(PREF_LAST, game[0]).apply();
        Intent i = new Intent(this, MainActivity.class);
        i.putExtra(MainActivity.EXTRA_GAME, game[0]);
        startActivity(i);
        finish();
    }

    // --- screens ---------------------------------------------------------------------------

    private LinearLayout screen(int gravity) {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setGravity(gravity);
        l.setBackgroundColor(Color.BLACK);
        int pad = (int) dp(24);
        l.setPadding(pad, (int) dp(8), pad, pad);
        return l;
    }

    private TextView text(LinearLayout parent, String s, int color, float size, int topDp) {
        TextView tv = new TextView(this);
        tv.setText(s);
        tv.setTextColor(color);
        if (size > 0) tv.setTextSize(size);
        tv.setGravity(Gravity.CENTER);
        tv.setPadding(0, (int) dp(topDp), 0, 0);
        parent.addView(tv);
        return tv;
    }

    private Button button(String label, View.OnClickListener click) {
        Button b = new Button(this);
        b.setText(label);
        b.setOnClickListener(click);
        return b;
    }

    private int widthFor(Button b) {
        b.measure(View.MeasureSpec.UNSPECIFIED, View.MeasureSpec.UNSPECIFIED);
        return b.getMeasuredWidth() + (int) dp(16);
    }

    private void showPicker(String error) {
        LinearLayout l = screen(Gravity.CENTER);
        text(l, "Mega Man game data needed", Color.WHITE, 22, 0);
        text(l, "Choose the folder with your game files: the one with MM.EXE (Mega Man) or MM3.EXE "
                + "(Mega Man 3) in it, or a folder with both games in it, any levels down. The app keeps "
                + "a copy of what each game reads. A folder named \"music\" in it is copied too, for "
                + "custom music.", Color.LTGRAY, 0, 16);
        if (error != null) text(l, error, Color.rgb(255, 120, 120), 0, 16);
        Button choose = button("Choose Folder", new View.OnClickListener() {
            @Override public void onClick(View v) { pickFolder(); }
        });
        l.addView(choose, new LinearLayout.LayoutParams(widthFor(choose), LinearLayout.LayoutParams.WRAP_CONTENT));
        setContentView(l);
        choose.requestFocus();
    }

    private void showCopying() {
        LinearLayout l = screen(Gravity.CENTER);
        l.addView(new ProgressBar(this));
        text(l, "Copying game data...", Color.WHITE, 0, 16);
        setContentView(l);
    }

    private void showGames(String status) {
        LinearLayout l = screen(Gravity.CENTER_HORIZONTAL);
        text(l, "mmdos-duo", Color.WHITE, 22, 0);
        if (status != null) text(l, status, Color.rgb(150, 220, 150), 0, 12);

        Button more = button("Add More Game Data", new View.OnClickListener() {
            @Override public void onClick(View v) { pickFolder(); }
        });
        int w = widthFor(more);
        Button first = null;
        for (final String[] g : GameData.GAMES) {
            if (GameData.ready(this, g)) {
                text(l, g[1] + " (" + GameData.fileCount(this, g) + " files)", Color.WHITE, 0, 12);
                Button play = button("Play " + g[1], new View.OnClickListener() {
                    @Override public void onClick(View v) { play(g); }
                });
                l.addView(play, new LinearLayout.LayoutParams(w, LinearLayout.LayoutParams.WRAP_CONTENT));
                if (first == null) first = play;
            } else {
                text(l, g[1] + " -- " + g[2] + " not found yet", Color.GRAY, 0, 12);
            }
        }
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(w, LinearLayout.LayoutParams.WRAP_CONTENT);
        p.topMargin = (int) dp(20);
        l.addView(more, p);
        if (logFile().isFile()) {
            Button log = button("Save Log", new View.OnClickListener() {
                @Override public void onClick(View v) { saveLog(); }
            });
            l.addView(log, new LinearLayout.LayoutParams(w, LinearLayout.LayoutParams.WRAP_CONTENT));
        }

        final SharedPreferences prefs = getSharedPreferences(PREFS, MODE_PRIVATE);
        CheckBox auto = new CheckBox(this);
        auto.setText("Start my last game straight away");
        auto.setTextColor(Color.LTGRAY);
        auto.setChecked(prefs.getBoolean(PREF_AUTO, false));
        auto.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
            @Override public void onCheckedChanged(CompoundButton b, boolean on) { prefs.edit().putBoolean(PREF_AUTO, on).apply(); }
        });
        LinearLayout.LayoutParams ap = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        ap.topMargin = (int) dp(12);
        l.addView(auto, ap);
        text(l, "In a game: MENU on screen, or Select/Back on a gamepad, opens the settings. "
                + "Quitting a game goes to the game list; Game data... there comes back here.", Color.GRAY, 0, 16);

        ScrollView scroll = new ScrollView(this);           /* when it does not fit */
        scroll.setBackgroundColor(Color.BLACK);
        scroll.setFillViewport(true);
        scroll.addView(l);
        setContentView(scroll);
        (first != null ? first : more).requestFocus();      /* for the d-pad */
    }

    // --- the log ----------------------------------------------------------------------------

    /* the game's log of its last run (platform/main.c, log_open): kept until the game starts again */
    private java.io.File logFile() {
        java.io.File dir = getExternalFilesDir(null);
        return new java.io.File(dir != null ? dir : getFilesDir(), "mmdos-duo.log");
    }

    /* "Save Log": the system's save dialog, to put a copy where it can be sent from */
    private void saveLog() {
        Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("text/plain");
        i.putExtra(Intent.EXTRA_TITLE, "mmdos-duo.log");
        try {
            startActivityForResult(i, REQ_SAVE_LOG);
        } catch (Exception e) {
            showGames("This device has no save dialog.");
        }
    }

    private void copyLog(Uri to) {
        String msg = "Log saved.";
        try (java.io.InputStream in = new java.io.FileInputStream(logFile());
             java.io.OutputStream out = getContentResolver().openOutputStream(to)) {
            if (out == null) throw new java.io.IOException("cannot write there");
            byte[] buf = new byte[16384];
            for (int r; (r = in.read(buf)) > 0; ) out.write(buf, 0, r);
        } catch (Exception e) {
            Log.e(TAG, "saving the log", e);
            msg = "Could not save the log: " + e.getMessage();
        }
        showGames(msg);
    }

    // --- the folder and the copy -----------------------------------------------------------

    private void pickFolder() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        String last = getSharedPreferences(PREFS, MODE_PRIVATE).getString(PREF_TREE, null);
        if (last != null && Build.VERSION.SDK_INT >= 26) {   /* the picker opens where it was */
            try {
                Uri t = Uri.parse(last);
                i.putExtra(DocumentsContract.EXTRA_INITIAL_URI,
                           DocumentsContract.buildDocumentUriUsingTree(t, DocumentsContract.getTreeDocumentId(t)));
            } catch (Exception e) { /* no starting place then */ }
        }
        try {
            startActivityForResult(i, REQ_PICK_FOLDER);
        } catch (Exception e) {
            showPicker("This device has no folder picker.");
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_SAVE_LOG) {
            if (resultCode == RESULT_OK && data != null && data.getData() != null) copyLog(data.getData());
            return;
        }
        if (requestCode != REQ_PICK_FOLDER) return;
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;   /* cancelled */
        final Uri tree = data.getData();
        try {
            getContentResolver().takePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (Exception e) { /* the copy works without it */ }
        getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(PREF_TREE, tree.toString()).apply();
        showCopying();
        new Thread(new Runnable() {
            @Override public void run() {
                String msg;
                try {
                    msg = GameData.copy(LauncherActivity.this, tree);
                    if (msg == null) msg = "";
                } catch (Exception e) {
                    Log.e(TAG, "copying the game files", e);
                    msg = "Could not copy the game files: " + e.getMessage();
                }
                final String result = msg;
                lastStatus = result;
                runOnUiThread(new Runnable() {
                    @Override public void run() {
                        if (GameData.anyReady(LauncherActivity.this)) showGames(result.isEmpty() ? null : result);
                        else showPicker(result.isEmpty() ? "No MM.EXE or MM3.EXE in that folder." : result);
                    }
                });
            }
        }).start();
    }

    // --- misc ------------------------------------------------------------------------------

    @Override
    protected void onResume() {
        super.onResume();
        setImmersive();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) setImmersive();
    }

    private float dp(float v) {
        DisplayMetrics m = getResources().getDisplayMetrics();
        return v * ((float) m.densityDpi / DisplayMetrics.DENSITY_DEFAULT) * sizeBias;
    }

    private void setImmersive() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }
}
