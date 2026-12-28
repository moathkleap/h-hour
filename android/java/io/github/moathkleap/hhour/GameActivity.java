package io.github.moathkleap.hhour;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.graphics.Rect;
import android.os.Build;
import android.os.Bundle;
import android.text.InputFilter;
import android.text.InputType;
import android.util.DisplayMetrics;
import android.view.DisplayCutout;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;

/** The window of the game: the whole screen, which stays lit. Everything else is in the native library. */
public class GameActivity extends NativeActivity {
    @Override protected void onCreate(Bundle state) {
        WindowManager.LayoutParams p = getWindow().getAttributes();
        if (Build.VERSION.SDK_INT >= 28) p.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        getWindow().setAttributes(p);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        super.onCreate(state);
        hideBars();
    }

    @Override public void onWindowFocusChanged(boolean here) {
        super.onWindowFocusChanged(here);
        if (here) hideBars();
    }

    /** The native side cannot begin twice in one process, so the process ends with its window. The battle was saved when the player left it. */
    @Override protected void onDestroy() {
        android.os.Process.killProcess(android.os.Process.myPid());
        super.onDestroy();
    }

    /** Width and height of the whole screen held sideways, and what a camera takes from its left and right end. */
    @SuppressWarnings("deprecation")
    public int[] look() {
        int w, h, left = 0, right = 0;
        if (Build.VERSION.SDK_INT >= 30) {
            final Rect r = getWindowManager().getMaximumWindowMetrics().getBounds();
            w = r.width();
            h = r.height();
        } else {
            final DisplayMetrics m = new DisplayMetrics();
            getWindowManager().getDefaultDisplay().getRealMetrics(m);
            w = m.widthPixels;
            h = m.heightPixels;
        }
        if (Build.VERSION.SDK_INT >= 28) {
            final WindowInsets all = getWindow().getDecorView().getRootWindowInsets();
            final DisplayCutout cut = all == null ? null : all.getDisplayCutout();
            if (cut != null) { left = cut.getSafeInsetLeft(); right = cut.getSafeInsetRight(); }
        }
        return new int[] {Math.max(w, h), Math.min(w, h), left, right};
    }

    private String answer;

    /** Asks for a line of text with the phone's own keyboard. Called by the game, which reads the answer with takeAnswer(). */
    public void ask(final String title, final String value, final int letters, final boolean plain, final String yes, final String no) {
        runOnUiThread(() -> {
            final EditText line = new EditText(this);
            line.setSingleLine(true);
            line.setText(value);
            line.setFilters(new InputFilter[] {new InputFilter.LengthFilter(letters)});
            line.setInputType(plain ? InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS | InputType.TYPE_TEXT_VARIATION_URI : InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_WORDS);
            line.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            line.setSelection(line.getText().length());
            final AlertDialog d = new AlertDialog.Builder(this).setTitle(title).setView(line)
                .setPositiveButton(yes, (w, i) -> give(line.getText().toString())).setNegativeButton(no, null).create();
            line.setOnEditorActionListener((v, action, event) -> { give(line.getText().toString()); d.dismiss(); return true; });
            d.setOnDismissListener(w -> hideBars());
            d.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
            d.show();
            line.requestFocus();
        });
    }

    private synchronized void give(String text) { answer = text; }

    /** The line that was typed, once; null while there is none. */
    public synchronized String takeAnswer() {
        final String a = answer;
        answer = null;
        return a;
    }

    private void hideBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController c = getWindow().getInsetsController();
            if (c == null) return;
            c.hide(WindowInsets.Type.systemBars());
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        } else {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }
}
