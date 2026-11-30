package de.vokabelsperre;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.provider.Settings;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

public class MainActivity extends Activity {

    private TextView status;
    private TextView counts;
    private ProgressBar bar;
    private TextView serviceState;
    private Button serviceButton;
    private final Runnable refresh = () -> runOnUiThread(this::update);

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        LinearLayout col = Ui.page(this);
        Ui.title(col, "Vokabelsperre");

        status = Ui.text(col, "");
        status.setTextSize(18);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        col.addView(bar, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, Ui.dp(this, 24)));
        counts = Ui.text(col, "");

        Ui.heading(col, "Lernen");
        Ui.button(col, "Phase6-App öffnen", v -> Ui.openPhase6App(this));
        Ui.button(col, "Phase6 im Web lernen (in dieser App)", v ->
                startActivity(new Intent(this, WebLearnActivity.class)));

        Ui.heading(col, "Einrichtung");
        serviceState = Ui.text(col, "");
        serviceButton = Ui.button(col, "Bedienungshilfe einschalten", v ->
                startActivity(new Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS)));
        Ui.button(col, "Erkennung einrichten (welche Klicks zählen)", v ->
                startActivity(new Intent(this, DetectionActivity.class)));
        Ui.button(col, "Einstellungen (Ziel, Zählweise, Sperre)", v ->
                Ui.withPin(this, "Einstellungen", () -> startActivity(new Intent(this, SettingsActivity.class))));
        Ui.hint(col, "So funktioniert's: Lerne ein paar Vokabeln in Phase6 und öffne dann "
                + "\"Erkennung einrichten\". Dort siehst du, welche Buttons du angetippt hast, und "
                + "legst fest, welche als neue Vokabel oder als Wiederholung zählen.");
    }

    @Override
    protected void onResume() {
        super.onResume();
        Store.get(this).addListener(refresh);
        update();
    }

    @Override
    protected void onPause() {
        super.onPause();
        Store.get(this).removeListener(refresh);
    }

    private void update() {
        Store s = Store.get(this);
        int prog = s.progress();
        int goal = s.goal();
        bar.setMax(goal);
        bar.setProgress(Math.min(prog, goal));
        String what;
        switch (s.countMode()) {
            case Store.COUNT_NEW: what = "neue Vokabeln"; break;
            case Store.COUNT_REV: what = "Wiederholungen"; break;
            default: what = "Vokabeln (neu + Wiederholung)";
        }
        String st = "Heute: " + prog + " / " + goal + " " + what;
        if (s.emergencyUnlockedToday()) st += "\nHeute per PIN entsperrt.";
        else if (s.goalReached()) st += "\nZiel erreicht – Handy ist frei.";
        else if (!s.lockEnabled()) st += "\nSperre ist ausgeschaltet.";
        else st += "\nNoch " + (goal - prog) + " bis zur Freigabe.";
        status.setText(st);

        counts.setText("Neue Vokabeln: " + s.learned(Store.NEW) + methodNote(s.method(Store.NEW))
                + "\nWiederholungen: " + s.learned(Store.REV) + methodNote(s.method(Store.REV)));

        boolean on = GuardService.isEnabled(this);
        serviceState.setText(on
                ? "Bedienungshilfe: eingeschaltet ✓"
                : "Bedienungshilfe: AUS – ohne sie wird nichts gesperrt und die Phase6-App nicht mitgelesen.");
        serviceButton.setText(on ? "Bedienungshilfe-Einstellungen" : "Bedienungshilfe einschalten");
    }

    private static String methodNote(String m) {
        switch (m) {
            case Store.M_OFF: return " (wird nicht gezählt)";
            case Store.M_REMAINING: return " (aus \"fällig\"-Zahl)";
            case Store.M_DIRECT: return " (abgelesen)";
            default: return "";
        }
    }
}
