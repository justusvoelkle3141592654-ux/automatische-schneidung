package de.vokabelsperre;

import android.accessibilityservice.AccessibilityService;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.provider.Settings;
import android.text.TextUtils;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.inputmethod.InputMethodInfo;
import android.view.inputmethod.InputMethodManager;

import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * Bedienungshilfe-Dienst:
 *  1. liest in der Phase6-App Bildschirmtext und Klicks mit (Quelle "app"),
 *  2. sperrt andere Apps, solange das Tagesziel nicht erreicht ist.
 */
public class GuardService extends AccessibilityService {

    private static final long SCREEN_THROTTLE_MS = 700;

    private long lastScreenRead = 0;
    private Set<String> systemAllowed = new HashSet<>();
    private long systemAllowedTime = 0;
    private String lastBlockedPkg = "";
    private long lastBlockTime = 0;

    public static boolean isEnabled(Context c) {
        String enabled = Settings.Secure.getString(c.getContentResolver(),
                Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES);
        if (enabled == null) return false;
        ComponentName me = new ComponentName(c, GuardService.class);
        TextUtils.SimpleStringSplitter sp = new TextUtils.SimpleStringSplitter(':');
        sp.setString(enabled);
        while (sp.hasNext()) {
            ComponentName cn = ComponentName.unflattenFromString(sp.next());
            if (me.equals(cn)) return true;
        }
        return false;
    }

    /** Phase6 wird am Paketnamen erkannt (enthält "phase6"). */
    public static boolean isPhase6(String pkg) {
        return pkg != null && pkg.toLowerCase(Locale.ROOT).contains("phase6");
    }

    @Override
    public void onAccessibilityEvent(AccessibilityEvent event) {
        if (event == null || event.getPackageName() == null) return;
        String pkg = event.getPackageName().toString();
        int type = event.getEventType();

        if (isPhase6(pkg)) {
            handlePhase6(event, type);
            return;
        }

        if (type == AccessibilityEvent.TYPE_WINDOW_STATE_CHANGED) {
            checkBlock(pkg);
        }
    }

    // ---------------- Phase6 mitlesen ----------------

    private void handlePhase6(AccessibilityEvent event, int type) {
        Store s = Store.get(this);
        if (type == AccessibilityEvent.TYPE_VIEW_CLICKED) {
            // Bildschirm vor dem Klick sichern, damit der Kontext-Check passt
            readScreen(true);
            String label = labelOf(event);
            if (!label.isEmpty()) s.onClick(Store.SRC_APP, label);
            return;
        }
        readScreen(false);
    }

    private void readScreen(boolean force) {
        long now = System.currentTimeMillis();
        if (!force && now - lastScreenRead < SCREEN_THROTTLE_MS) return;
        lastScreenRead = now;
        AccessibilityNodeInfo root = getRootInActiveWindow();
        if (root == null) return;
        if (root.getPackageName() == null || !isPhase6(root.getPackageName().toString())) return;
        StringBuilder sb = new StringBuilder();
        collectText(root, sb, 0);
        Store.get(this).onScreen(Store.SRC_APP, sb.toString());
    }

    private static void collectText(AccessibilityNodeInfo n, StringBuilder sb, int depth) {
        if (n == null || depth > 40 || sb.length() > 20000) return;
        CharSequence t = n.getText();
        CharSequence d = n.getContentDescription();
        if (t != null && t.length() > 0) sb.append(t).append('\n');
        else if (d != null && d.length() > 0) sb.append(d).append('\n');
        for (int i = 0; i < n.getChildCount(); i++) {
            collectText(n.getChild(i), sb, depth + 1);
        }
    }

    private static String labelOf(AccessibilityEvent e) {
        StringBuilder sb = new StringBuilder();
        for (CharSequence cs : e.getText()) {
            if (cs != null && cs.length() > 0) {
                if (sb.length() > 0) sb.append(' ');
                sb.append(cs);
            }
        }
        if (sb.length() == 0 && e.getContentDescription() != null) sb.append(e.getContentDescription());
        if (sb.length() == 0) {
            AccessibilityNodeInfo src = e.getSource();
            if (src != null) collectText(src, sb, 0);
        }
        return Store.normalize(sb.toString());
    }

    // ---------------- Sperre ----------------

    private void checkBlock(String pkg) {
        Store s = Store.get(this);
        if (!s.lockEnabled() || s.goalReached()) return;
        if (isAllowed(pkg)) return;

        long now = System.currentTimeMillis();
        if (pkg.equals(lastBlockedPkg) && now - lastBlockTime < 800) return;
        lastBlockedPkg = pkg;
        lastBlockTime = now;

        Intent i = new Intent(this, LockActivity.class);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TOP);
        i.putExtra(LockActivity.EXTRA_BLOCKED_PKG, pkg);
        startActivity(i);
    }

    private boolean isAllowed(String pkg) {
        if (pkg.equals(getPackageName())) return true;
        if (isPhase6(pkg)) return true;
        if (pkg.equals("android") || pkg.equals("com.android.systemui")) return true;
        if (Store.get(this).allowSettings() && pkg.equals("com.android.settings")) return true;
        if (Store.get(this).extraAllowedApps().contains(pkg)) return true;
        return systemAllowed().contains(pkg);
    }

    /** Startbildschirm, Telefon/Notruf und Tastaturen bleiben immer erlaubt. */
    private Set<String> systemAllowed() {
        long now = System.currentTimeMillis();
        if (now - systemAllowedTime < 60_000 && !systemAllowed.isEmpty()) return systemAllowed;
        Set<String> set = new HashSet<>();
        PackageManager pm = getPackageManager();

        Intent home = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME);
        for (ResolveInfo ri : pm.queryIntentActivities(home, 0)) set.add(ri.activityInfo.packageName);

        Intent dial = new Intent(Intent.ACTION_DIAL);
        for (ResolveInfo ri : pm.queryIntentActivities(dial, 0)) set.add(ri.activityInfo.packageName);
        set.add("com.android.phone");
        set.add("com.android.server.telecom");
        set.add("com.android.emergency");

        InputMethodManager imm = (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
        if (imm != null) {
            List<InputMethodInfo> list = imm.getEnabledInputMethodList();
            for (InputMethodInfo info : list) set.add(info.getPackageName());
        }
        systemAllowed = set;
        systemAllowedTime = now;
        return set;
    }

    @Override
    public void onInterrupt() { }
}
