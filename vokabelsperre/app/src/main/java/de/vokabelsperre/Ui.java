package de.vokabelsperre;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Typeface;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

/** Kleine Helfer, damit die Oberflächen ohne XML-Layouts auskommen. */
final class Ui {
    private Ui() { }

    static int dp(Context c, int v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, c.getResources().getDisplayMetrics());
    }

    /** Scrollbare Spalte als Inhalt der Activity. */
    static LinearLayout page(Activity a) {
        ScrollView sv = new ScrollView(a);
        sv.setFillViewport(true);
        LinearLayout col = new LinearLayout(a);
        col.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(a, 16);
        col.setPadding(pad, pad, pad, pad);
        sv.addView(col, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        sv.setFitsSystemWindows(true);
        a.setContentView(sv);
        return col;
    }

    static TextView title(LinearLayout parent, String s) {
        TextView t = text(parent, s);
        t.setTextSize(22);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    static TextView heading(LinearLayout parent, String s) {
        TextView t = text(parent, s);
        t.setTextSize(17);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        ((LinearLayout.LayoutParams) t.getLayoutParams()).topMargin = dp(parent.getContext(), 20);
        return t;
    }

    static TextView text(LinearLayout parent, String s) {
        TextView t = new TextView(parent.getContext());
        t.setText(s);
        t.setTextSize(15);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(parent.getContext(), 6);
        parent.addView(t, lp);
        return t;
    }

    static TextView hint(LinearLayout parent, String s) {
        TextView t = text(parent, s);
        t.setTextSize(13);
        t.setAlpha(0.7f);
        return t;
    }

    static Button button(LinearLayout parent, String s, View.OnClickListener l) {
        Button b = new Button(parent.getContext());
        b.setText(s);
        b.setAllCaps(false);
        b.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(parent.getContext(), 8);
        parent.addView(b, lp);
        return b;
    }

    static EditText field(LinearLayout parent, String value, boolean multiLine) {
        EditText e = new EditText(parent.getContext());
        e.setText(value);
        if (multiLine) {
            e.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE);
            e.setMinLines(2);
            e.setGravity(Gravity.TOP | Gravity.START);
        } else {
            e.setInputType(InputType.TYPE_CLASS_TEXT);
            e.setSingleLine(true);
        }
        parent.addView(e, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        return e;
    }

    static void toast(Context c, String s) { Toast.makeText(c, s, Toast.LENGTH_SHORT).show(); }

    /** Öffnet die Phase6-App (erstes installiertes Paket mit "phase6" im Namen). */
    static boolean openPhase6App(Context c) {
        PackageManager pm = c.getPackageManager();
        Intent launcher = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER);
        for (android.content.pm.ResolveInfo ri : pm.queryIntentActivities(launcher, 0)) {
            String pkg = ri.activityInfo.packageName;
            if (GuardService.isPhase6(pkg)) {
                Intent i = pm.getLaunchIntentForPackage(pkg);
                if (i != null) {
                    i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    c.startActivity(i);
                    return true;
                }
            }
        }
        toast(c, "Phase6-App nicht gefunden. Ist sie installiert?");
        return false;
    }

    /** Fragt die PIN ab (falls gesetzt) und führt dann onOk aus. */
    static void withPin(Activity a, String reason, Runnable onOk) {
        String pin = Store.get(a).pin();
        if (pin.isEmpty()) { onOk.run(); return; }
        EditText e = new EditText(a);
        e.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_VARIATION_PASSWORD);
        new AlertDialog.Builder(a)
                .setTitle(reason)
                .setMessage("PIN eingeben")
                .setView(e)
                .setPositiveButton("OK", (d, w) -> {
                    if (pin.equals(e.getText().toString())) onOk.run();
                    else toast(a, "Falsche PIN");
                })
                .setNegativeButton("Abbrechen", null)
                .show();
    }
}
