package de.vokabelsperre;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.os.Bundle;
import android.widget.CheckBox;
import android.widget.LinearLayout;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/** Auswahl zusätzlicher Apps, die trotz Sperre erlaubt sind. */
public class AppPickerActivity extends Activity {

    private final Set<String> selected = new HashSet<>();

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Store s = Store.get(this);
        selected.addAll(s.extraAllowedApps());
        LinearLayout col = Ui.page(this);
        Ui.title(col, "Erlaubte Apps");
        Ui.hint(col, "Diese Apps bleiben auch vor Erreichen des Ziels nutzbar.");

        PackageManager pm = getPackageManager();
        Intent launcher = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER);
        List<ResolveInfo> apps = new ArrayList<>(pm.queryIntentActivities(launcher, 0));
        apps.sort((x, y) -> x.loadLabel(pm).toString().compareToIgnoreCase(y.loadLabel(pm).toString()));
        Set<String> seen = new HashSet<>();
        for (ResolveInfo ri : apps) {
            String pkg = ri.activityInfo.packageName;
            if (!seen.add(pkg) || pkg.equals(getPackageName()) || GuardService.isPhase6(pkg)) continue;
            CheckBox c = new CheckBox(this);
            c.setText(ri.loadLabel(pm));
            c.setChecked(selected.contains(pkg));
            c.setOnCheckedChangeListener((v, on) -> {
                if (on) selected.add(pkg); else selected.remove(pkg);
                s.setExtraAllowedApps(selected);
            });
            col.addView(c);
        }
    }
}
