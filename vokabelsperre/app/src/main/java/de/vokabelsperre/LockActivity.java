package de.vokabelsperre;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Wird über gesperrten Apps angezeigt, bis das Tagesziel erreicht ist. */
public class LockActivity extends Activity {

    public static final String EXTRA_BLOCKED_PKG = "blocked";

    private TextView info;
    private final Runnable refresh = () -> runOnUiThread(this::update);

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        LinearLayout col = Ui.page(this);
        Ui.title(col, "Erst Vokabeln lernen 🔒");
        info = Ui.text(col, "");
        info.setTextSize(18);

        Ui.button(col, "Phase6-App öffnen", v -> { Ui.openPhase6App(this); finish(); });
        Ui.button(col, "Phase6 im Web lernen", v -> {
            startActivity(new Intent(this, WebLearnActivity.class));
            finish();
        });
        Ui.button(col, "Telefon / Notruf", v -> {
            Intent i = new Intent(Intent.ACTION_DIAL);
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(i);
        });
        Ui.button(col, "Zum Startbildschirm", v -> goHome());
        if (!Store.get(this).pin().isEmpty()) {
            Ui.button(col, "Notfall: mit PIN für heute entsperren", v ->
                    Ui.withPin(this, "Notfall-Entsperrung", () -> {
                        Store.get(this).emergencyUnlock();
                        finish();
                    }));
        }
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
        if (s.goalReached() || !s.lockEnabled()) { finish(); return; }
        info.setText("Heute: " + s.progress() + " / " + s.goal()
                + "\nNoch " + (s.goal() - s.progress()) + " Vokabeln, dann ist das Handy frei.");
    }

    private void goHome() {
        Intent home = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME);
        home.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        startActivity(home);
        finish();
    }

    @Override
    public void onBackPressed() {
        // Zurück führt nicht in die gesperrte App, sondern zum Startbildschirm.
        goHome();
    }
}
