package de.vokabelsperre;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.os.Bundle;
import android.text.InputType;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.TextView;

public class SettingsActivity extends Activity {

    private EditText goal;
    private RadioGroup countMode;
    private CheckBox lock, srcApp, srcWeb, allowSettings;
    private EditText webUrl, pin;
    private final CatViews newViews = new CatViews();
    private final CatViews revViews = new CatViews();

    private static final class CatViews {
        RadioGroup method;
        EditText context;
        EditText regex;
        TextView test;
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Store s = Store.get(this);
        LinearLayout col = Ui.page(this);
        Ui.title(col, "Einstellungen");

        Ui.heading(col, "Tagesziel");
        goal = Ui.field(col, String.valueOf(s.goal()), false);
        goal.setInputType(InputType.TYPE_CLASS_NUMBER);

        Ui.heading(col, "Was zählt zum Ziel?");
        countMode = radios(col, new String[]{"Neue Vokabeln + Wiederholungen zusammen", "Nur neue Vokabeln", "Nur Wiederholungen"},
                new String[]{Store.COUNT_BOTH, Store.COUNT_NEW, Store.COUNT_REV}, s.countMode());

        Ui.heading(col, "Sperre");
        lock = check(col, "Handy sperren, bis das Ziel erreicht ist", s.lockEnabled());
        allowSettings = check(col, "Android-Einstellungen trotz Sperre erlauben", s.allowSettings());
        Ui.hint(col, "Immer erlaubt: Phase6, diese App, Startbildschirm, Telefon/Notruf, Tastatur. "
                + "Wenn du die Einstellungen sperrst, kannst du die Bedienungshilfe nicht mehr so leicht "
                + "abschalten – aber auch selbst nichts mehr am Handy einstellen, bis das Ziel erreicht ist.");
        Ui.button(col, "Weitere erlaubte Apps wählen", v -> startActivity(new Intent(this, AppPickerActivity.class)));

        Ui.heading(col, "Woher wird gezählt?");
        srcApp = check(col, "A: Phase6-App (über die Bedienungshilfe)", s.sourceEnabled(Store.SRC_APP));
        srcWeb = check(col, "B: Phase6-Webseite in dieser App", s.sourceEnabled(Store.SRC_WEB));
        Ui.text(col, "Startadresse für B:");
        webUrl = Ui.field(col, s.webUrl(), false);
        webUrl.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);

        catSection(col, s, Store.NEW, "Erkennung: neue Vokabeln", newViews);
        catSection(col, s, Store.REV, "Erkennung: Wiederholungen", revViews);

        Ui.heading(col, "PIN (optional)");
        pin = Ui.field(col, s.pin(), false);
        pin.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_VARIATION_PASSWORD);
        Ui.hint(col, "Schützt diese Einstellungen und erlaubt eine Notfall-Entsperrung für den Tag. "
                + "Leer lassen = keine PIN. Gib die PIN am besten jemand anderem (z. B. deinen Eltern).");

        Ui.button(col, "Speichern", v -> save());

        Ui.heading(col, "Sonstiges");
        Ui.button(col, "Heutige Zähler zurücksetzen", v -> new AlertDialog.Builder(this)
                .setMessage("Alle heutigen Zähler auf 0 setzen?")
                .setPositiveButton("Zurücksetzen", (d, w) -> { s.resetToday(); Ui.toast(this, "Zurückgesetzt"); })
                .setNegativeButton("Abbrechen", null).show());
    }

    private void catSection(LinearLayout col, Store s, String cat, String title, CatViews v) {
        Ui.heading(col, title);
        v.method = radios(col, new String[]{
                        "Klicks zählen (Buttons unter \"Erkennung einrichten\" festlegen)",
                        "\"Fällig\"-Zahl ablesen (gelernt = höchster Wert heute − aktueller Wert)",
                        "\"Heute gelernt\"-Zahl direkt ablesen",
                        "Nicht zählen"},
                new String[]{Store.M_CLICKS, Store.M_REMAINING, Store.M_DIRECT, Store.M_OFF}, s.method(cat));

        Ui.text(col, "Nur bei Klicks: nur zählen, wenn der Bildschirm diesen Text enthält (optional):");
        v.context = Ui.field(col, s.context(cat), false);

        Ui.text(col, "Nur beim Ablesen: Suchmuster (regulärer Ausdruck, Zahl in Klammern):");
        v.regex = Ui.field(col, s.regex(cat), false);
        Ui.hint(col, "Beispiel: Steht in Phase6 \"23 fällig\", passt das Muster  (\\d+)\\s*fällig . "
                + "Den echten Text siehst du unter \"Erkennung einrichten\" → \"Aktueller Bildschirmtext\".");
        v.test = Ui.hint(col, "");
        Ui.button(col, "Muster am aktuellen Bildschirmtext testen", x -> {
            String r = v.regex.getText().toString().trim();
            if (r.isEmpty()) { v.test.setText("Kein Muster eingegeben."); return; }
            if (!Store.isValidRegex(r)) { v.test.setText("Muster ist ungültig."); return; }
            Integer a = Store.extractNumber(r, s.lastScreen(Store.SRC_APP));
            Integer w = Store.extractNumber(r, s.lastScreen(Store.SRC_WEB));
            v.test.setText("App: " + (a == null ? "kein Treffer" : a) + " · Web: " + (w == null ? "kein Treffer" : w));
        });
    }

    private void save() {
        Store s = Store.get(this);
        int g;
        try { g = Integer.parseInt(goal.getText().toString().trim()); } catch (NumberFormatException e) { g = 0; }
        if (g < 1) { Ui.toast(this, "Bitte ein Ziel von mindestens 1 eingeben."); return; }
        for (CatViews v : new CatViews[]{newViews, revViews}) {
            String r = v.regex.getText().toString().trim();
            if (!r.isEmpty() && !Store.isValidRegex(r)) { Ui.toast(this, "Ein Suchmuster ist ungültig."); return; }
        }
        String url = webUrl.getText().toString().trim();
        if (!url.startsWith("https://") && !url.startsWith("http://")) { Ui.toast(this, "Startadresse muss mit https:// beginnen."); return; }

        s.setGoal(g);
        s.setCountMode((String) findViewById(countMode.getCheckedRadioButtonId()).getTag());
        s.setLockEnabled(lock.isChecked());
        s.setAllowSettings(allowSettings.isChecked());
        s.setSourceEnabled(Store.SRC_APP, srcApp.isChecked());
        s.setSourceEnabled(Store.SRC_WEB, srcWeb.isChecked());
        s.setWebUrl(url);
        saveCat(s, Store.NEW, newViews);
        saveCat(s, Store.REV, revViews);
        s.setPin(pin.getText().toString().trim());
        Ui.toast(this, "Gespeichert");
        finish();
    }

    private void saveCat(Store s, String cat, CatViews v) {
        s.setMethod(cat, (String) findViewById(v.method.getCheckedRadioButtonId()).getTag());
        s.setContext(cat, v.context.getText().toString());
        s.setRegex(cat, v.regex.getText().toString());
    }

    private RadioGroup radios(LinearLayout col, String[] labels, String[] values, String current) {
        RadioGroup g = new RadioGroup(this);
        for (int i = 0; i < labels.length; i++) {
            RadioButton rb = new RadioButton(this);
            rb.setId(android.view.View.generateViewId());
            rb.setText(labels[i]);
            rb.setTag(values[i]);
            g.addView(rb);
            if (values[i].equals(current)) g.check(rb.getId());
        }
        if (g.getCheckedRadioButtonId() == -1) g.check(g.getChildAt(0).getId());
        col.addView(g);
        return g;
    }

    private CheckBox check(LinearLayout col, String label, boolean checked) {
        CheckBox c = new CheckBox(this);
        c.setText(label);
        c.setChecked(checked);
        col.addView(c);
        return c;
    }
}
