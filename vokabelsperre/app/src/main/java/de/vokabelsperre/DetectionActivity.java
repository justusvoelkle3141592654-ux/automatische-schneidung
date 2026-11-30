package de.vokabelsperre;

import android.app.Activity;
import android.os.Bundle;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * Einrichtung der Erkennung: zeigt die zuletzt angetippten Buttons in Phase6.
 * Ein Tipp auf "Neu" oder "Wiederholung" legt fest, dass dieser Button künftig zählt.
 */
public class DetectionActivity extends Activity {

    private LinearLayout col;
    private final Runnable refresh = () -> runOnUiThread(this::build);

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        col = Ui.page(this);
        build();
    }

    @Override
    protected void onResume() {
        super.onResume();
        Store.get(this).addListener(refresh);
        build();
    }

    @Override
    protected void onPause() {
        super.onPause();
        Store.get(this).removeListener(refresh);
    }

    private void build() {
        Store s = Store.get(this);
        col.removeAllViews();
        Ui.title(col, "Erkennung einrichten");
        Ui.hint(col, "1. Lerne in Phase6 (App oder Web) ein paar Vokabeln.\n"
                + "2. Komm hierher zurück. Unten stehen die Buttons, die du angetippt hast.\n"
                + "3. Tippe bei einem Antwort-Button auf \"Neu\" oder \"Wiederholung\". Ab dann zählt jeder Tipp darauf.\n"
                + "Tipp: Wähle Buttons, die du genau einmal pro Vokabel drückst (z. B. die Antwort-Buttons), "
                + "nicht \"Weiter\" oder \"Zurück\".");

        section(s, Store.NEW, "Zählt als NEUE Vokabel");
        section(s, Store.REV, "Zählt als WIEDERHOLUNG");

        Ui.heading(col, "Zuletzt angetippt");
        List<Store.LogEntry> log = s.clickLog();
        if (log.isEmpty()) {
            Ui.hint(col, "Noch nichts erkannt. Ist die Bedienungshilfe an (für die App) "
                    + "bzw. lernst du über \"Phase6 im Web lernen\"?");
        }
        SimpleDateFormat f = new SimpleDateFormat("HH:mm:ss", Locale.GERMANY);
        for (Store.LogEntry e : log) {
            String src = Store.SRC_APP.equals(e.source) ? "App" : "Web";
            String counted = e.countedAs == null ? "nicht gezählt"
                    : (Store.NEW.equals(e.countedAs) ? "gezählt: neu" : "gezählt: Wiederholung");
            TextView t = Ui.text(col, "„" + e.label + "“");
            t.setTextSize(16);
            Ui.hint(col, f.format(new Date(e.time)) + " · " + src + " · " + counted);
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            col.addView(row);
            smallButton(row, "Neu", () -> assign(Store.NEW, e.label));
            smallButton(row, "Wiederholung", () -> assign(Store.REV, e.label));
        }

        Ui.heading(col, "Aktueller Bildschirmtext");
        Ui.hint(col, "Nur für die Methoden \"fällig-Zahl\" und \"Zahl direkt\" in den Einstellungen. "
                + "Hier siehst du, welchen Text die App gerade in Phase6 lesen kann.");
        for (String src : new String[]{Store.SRC_APP, Store.SRC_WEB}) {
            String txt = s.lastScreen(src);
            Ui.text(col, Store.SRC_APP.equals(src) ? "Phase6-App:" : "Phase6-Web:");
            TextView t = Ui.hint(col, txt.isEmpty() ? "(noch nichts gelesen)"
                    : (txt.length() > 3000 ? txt.substring(0, 3000) + " …" : txt));
            t.setTextIsSelectable(true);
        }
    }

    private void section(Store s, String cat, String title) {
        Ui.heading(col, title);
        if (!Store.M_CLICKS.equals(s.method(cat))) {
            Ui.hint(col, "Für diese Kategorie ist in den Einstellungen nicht \"Klicks zählen\" gewählt.");
            return;
        }
        List<String> labels = s.labels(cat);
        if (labels.isEmpty()) Ui.hint(col, "Noch keine Buttons festgelegt.");
        for (String l : labels) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            col.addView(row);
            TextView t = new TextView(this);
            t.setText("„" + l + "“");
            t.setTextSize(15);
            row.addView(t, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
            smallButton(row, "Entfernen", () -> Ui.withPin(this, "Button entfernen", () -> {
                List<String> cur = s.labels(cat);
                cur.remove(l);
                s.setLabels(cat, cur);
            }));
        }
    }

    private void assign(String cat, String label) {
        Store s = Store.get(this);
        if (!Store.M_CLICKS.equals(s.method(cat))) {
            Ui.toast(this, "Für diese Kategorie ist nicht \"Klicks zählen\" eingestellt.");
            return;
        }
        // Ein Button soll nur in einer Kategorie zählen.
        String other = Store.NEW.equals(cat) ? Store.REV : Store.NEW;
        List<String> o = s.labels(other);
        o.removeIf(x -> x.equalsIgnoreCase(label));
        s.setLabels(other, o);
        s.addLabel(cat, label);
        Ui.toast(this, "„" + label + "“ zählt ab jetzt als " + (Store.NEW.equals(cat) ? "neue Vokabel" : "Wiederholung"));
    }

    private void smallButton(LinearLayout row, String text, Runnable r) {
        Button b = new Button(this);
        b.setText(text);
        b.setAllCaps(false);
        b.setOnClickListener(v -> r.run());
        row.addView(b, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
    }
}
