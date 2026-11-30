package de.vokabelsperre;

import android.content.Context;
import android.content.SharedPreferences;

import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.HashSet;
import java.util.LinkedList;
import java.util.List;
import java.util.Locale;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.regex.PatternSyntaxException;

/**
 * Einstellungen, Tageszähler und Erkennungslogik.
 *
 * Zwei Kategorien werden gezählt: NEW (neue Vokabeln) und REV (Wiederholungen).
 * Für jede Kategorie gibt es eine Erkennungsmethode:
 *   clicks    - Klicks auf bestimmte Buttons in Phase6 zählen (z. B. Antwort-Buttons)
 *   remaining - eine "noch fällig"-Zahl ablesen; gelernt = höchster Wert heute - aktueller Wert
 *   direct    - eine "heute gelernt"-Zahl direkt ablesen
 *   off       - nicht zählen
 *
 * Quellen: "app" (Phase6-App über die Bedienungshilfe) und "web" (Phase6-Webseite in dieser App).
 */
public final class Store {

    public static final String NEW = "new";
    public static final String REV = "rev";

    public static final String COUNT_NEW = "new";
    public static final String COUNT_REV = "rev";
    public static final String COUNT_BOTH = "both";

    public static final String M_CLICKS = "clicks";
    public static final String M_REMAINING = "remaining";
    public static final String M_DIRECT = "direct";
    public static final String M_OFF = "off";

    public static final String SRC_APP = "app";
    public static final String SRC_WEB = "web";

    public static final String DEFAULT_WEB_URL = "https://www.phase-6.de/classic/service/user/login.html";

    private static final long CLICK_DEBOUNCE_MS = 350;

    private static Store instance;

    private final SharedPreferences p;
    private final List<Runnable> listeners = new ArrayList<>();

    // Protokoll für die Einrichtung (nur im Speicher)
    public static final class LogEntry {
        public final long time;
        public final String source;
        public final String label;
        public final String countedAs; // null, NEW oder REV

        LogEntry(long time, String source, String label, String countedAs) {
            this.time = time;
            this.source = source;
            this.label = label;
            this.countedAs = countedAs;
        }
    }

    private final LinkedList<LogEntry> clickLog = new LinkedList<>();
    private String lastScreenApp = "";
    private String lastScreenWeb = "";
    private String lastClickLabel = "";
    private long lastClickTime = 0;

    public static synchronized Store get(Context c) {
        if (instance == null) instance = new Store(c.getApplicationContext());
        return instance;
    }

    private Store(Context c) {
        p = c.getSharedPreferences("vokabelsperre", Context.MODE_PRIVATE);
    }

    // ---------------- Listener ----------------

    public synchronized void addListener(Runnable r) { listeners.add(r); }

    public synchronized void removeListener(Runnable r) { listeners.remove(r); }

    private void notifyListeners() {
        List<Runnable> copy;
        synchronized (this) { copy = new ArrayList<>(listeners); }
        for (Runnable r : copy) r.run();
    }

    // ---------------- Einstellungen ----------------

    public int goal() { return p.getInt("goal", 50); }
    public void setGoal(int g) { p.edit().putInt("goal", Math.max(1, g)).apply(); notifyListeners(); }

    public String countMode() { return p.getString("countMode", COUNT_BOTH); }
    public void setCountMode(String m) { p.edit().putString("countMode", m).apply(); notifyListeners(); }

    public boolean lockEnabled() { return p.getBoolean("lockEnabled", true); }
    public void setLockEnabled(boolean b) { p.edit().putBoolean("lockEnabled", b).apply(); notifyListeners(); }

    public boolean sourceEnabled(String src) { return p.getBoolean("src_" + src, true); }
    public void setSourceEnabled(String src, boolean b) { p.edit().putBoolean("src_" + src, b).apply(); }

    public boolean allowSettings() { return p.getBoolean("allowSettings", true); }
    public void setAllowSettings(boolean b) { p.edit().putBoolean("allowSettings", b).apply(); }

    public String webUrl() { return p.getString("webUrl", DEFAULT_WEB_URL); }
    public void setWebUrl(String u) { p.edit().putString("webUrl", u).apply(); }

    public String pin() { return p.getString("pin", ""); }
    public void setPin(String pin) { p.edit().putString("pin", pin).apply(); }

    public String method(String cat) { return p.getString("method_" + cat, M_CLICKS); }
    public void setMethod(String cat, String m) { p.edit().putString("method_" + cat, m).apply(); notifyListeners(); }

    /** Button-Beschriftungen, die als Klick gezählt werden (eine pro Zeile). */
    public List<String> labels(String cat) {
        List<String> out = new ArrayList<>();
        for (String s : p.getString("labels_" + cat, "").split("\n")) {
            String t = s.trim();
            if (!t.isEmpty()) out.add(t);
        }
        return out;
    }

    public void setLabels(String cat, List<String> labels) {
        StringBuilder sb = new StringBuilder();
        for (String l : labels) {
            String t = l.trim();
            if (t.isEmpty()) continue;
            if (sb.length() > 0) sb.append('\n');
            sb.append(t);
        }
        p.edit().putString("labels_" + cat, sb.toString()).apply();
        notifyListeners();
    }

    public void addLabel(String cat, String label) {
        List<String> l = labels(cat);
        for (String s : l) if (s.equalsIgnoreCase(label.trim())) return;
        l.add(label.trim());
        setLabels(cat, l);
    }

    /** Optional: Klicks nur zählen, wenn der Bildschirm diesen Text enthält. */
    public String context(String cat) { return p.getString("context_" + cat, ""); }
    public void setContext(String cat, String c) { p.edit().putString("context_" + cat, c.trim()).apply(); }

    /** Regulärer Ausdruck für die Methoden "remaining" und "direct". Gruppe 1 = Zahl. */
    public String regex(String cat) { return p.getString("regex_" + cat, ""); }
    public void setRegex(String cat, String r) { p.edit().putString("regex_" + cat, r.trim()).apply(); }

    public Set<String> extraAllowedApps() {
        return new HashSet<>(p.getStringSet("extraApps", new HashSet<>()));
    }

    public void setExtraAllowedApps(Set<String> s) { p.edit().putStringSet("extraApps", new HashSet<>(s)).apply(); }

    // ---------------- Tageszähler ----------------

    public static String today() {
        return new SimpleDateFormat("yyyy-MM-dd", Locale.GERMANY).format(new Date());
    }

    private String k(String name, String cat) { return "d_" + today() + "_" + name + "_" + cat; }

    private void cleanupOldDays() {
        String prefix = "d_" + today() + "_";
        SharedPreferences.Editor e = null;
        for (String key : p.getAll().keySet()) {
            if (key.startsWith("d_") && !key.startsWith(prefix)) {
                if (e == null) e = p.edit();
                e.remove(key);
            }
        }
        if (e != null) e.apply();
    }

    /** Heute gelernte Anzahl einer Kategorie, je nach Methode. */
    public int learned(String cat) {
        String m = method(cat);
        switch (m) {
            case M_CLICKS:
                return p.getInt(k("clicks", cat), 0);
            case M_REMAINING: {
                int max = p.getInt(k("max", cat), -1);
                int last = p.getInt(k("last", cat), -1);
                if (max < 0 || last < 0) return 0;
                return Math.max(0, max - last);
            }
            case M_DIRECT:
                return Math.max(0, p.getInt(k("direct", cat), 0));
            default:
                return 0;
        }
    }

    public int progress() {
        switch (countMode()) {
            case COUNT_NEW: return learned(NEW);
            case COUNT_REV: return learned(REV);
            default: return learned(NEW) + learned(REV);
        }
    }

    public boolean goalReached() {
        if (p.getString("emergencyDay", "").equals(today())) return true;
        return progress() >= goal();
    }

    public boolean emergencyUnlockedToday() { return p.getString("emergencyDay", "").equals(today()); }

    public void emergencyUnlock() { p.edit().putString("emergencyDay", today()).apply(); notifyListeners(); }

    public void resetToday() {
        cleanupOldDays();
        SharedPreferences.Editor e = p.edit();
        String prefix = "d_" + today() + "_";
        for (String key : p.getAll().keySet()) if (key.startsWith(prefix)) e.remove(key);
        e.remove("emergencyDay");
        e.apply();
        notifyListeners();
    }

    // ---------------- Erkennung ----------------

    /** Ein Klick in Phase6 (App oder Web). */
    public void onClick(String source, String rawLabel) {
        if (!sourceEnabled(source)) return;
        String label = normalize(rawLabel);
        if (label.isEmpty() || label.length() > 120) return;

        long now = System.currentTimeMillis();
        String countedAs = null;
        synchronized (this) {
            if (label.equals(lastClickLabel) && now - lastClickTime < CLICK_DEBOUNCE_MS) return;
            lastClickLabel = label;
            lastClickTime = now;
        }

        cleanupOldDays();
        String screen = SRC_APP.equals(source) ? lastScreenApp : lastScreenWeb;
        for (String cat : new String[]{NEW, REV}) {
            if (!M_CLICKS.equals(method(cat))) continue;
            if (!matchesLabel(cat, label)) continue;
            String ctx = context(cat);
            if (!ctx.isEmpty() && !screen.toLowerCase(Locale.GERMANY).contains(ctx.toLowerCase(Locale.GERMANY))) continue;
            p.edit().putInt(k("clicks", cat), p.getInt(k("clicks", cat), 0) + 1).apply();
            countedAs = cat;
            break; // ein Klick zählt nur einmal
        }

        synchronized (this) {
            clickLog.addFirst(new LogEntry(now, source, label, countedAs));
            while (clickLog.size() > 80) clickLog.removeLast();
        }
        notifyListeners();
    }

    private boolean matchesLabel(String cat, String label) {
        for (String l : labels(cat)) if (l.equalsIgnoreCase(label)) return true;
        return false;
    }

    /** Der aktuell sichtbare Text in Phase6 (App oder Web). */
    public void onScreen(String source, String text) {
        if (!sourceEnabled(source)) return;
        if (text == null) text = "";
        synchronized (this) {
            if (SRC_APP.equals(source)) lastScreenApp = text;
            else lastScreenWeb = text;
        }
        cleanupOldDays();
        boolean changed = false;
        for (String cat : new String[]{NEW, REV}) {
            String m = method(cat);
            if (!M_REMAINING.equals(m) && !M_DIRECT.equals(m)) continue;
            Integer n = extractNumber(regex(cat), text);
            if (n == null) continue;
            SharedPreferences.Editor e = p.edit();
            if (M_REMAINING.equals(m)) {
                int max = p.getInt(k("max", cat), -1);
                if (n > max) e.putInt(k("max", cat), n);
                e.putInt(k("last", cat), n);
            } else {
                int cur = p.getInt(k("direct", cat), 0);
                if (n > cur) e.putInt(k("direct", cat), n);
            }
            e.apply();
            changed = true;
        }
        if (changed) notifyListeners();
    }

    /** Liefert die Zahl aus Gruppe 1 (oder die erste Zahl im Treffer), sonst null. */
    public static Integer extractNumber(String regex, String text) {
        if (regex == null || regex.isEmpty() || text == null) return null;
        try {
            Matcher m = Pattern.compile(regex, Pattern.CASE_INSENSITIVE | Pattern.UNICODE_CASE).matcher(text);
            if (!m.find()) return null;
            String s = m.groupCount() >= 1 && m.group(1) != null ? m.group(1) : m.group();
            Matcher d = Pattern.compile("\\d+").matcher(s);
            if (!d.find()) return null;
            return Integer.parseInt(d.group());
        } catch (PatternSyntaxException | NumberFormatException e) {
            return null;
        }
    }

    public static boolean isValidRegex(String regex) {
        try {
            Pattern.compile(regex);
            return true;
        } catch (PatternSyntaxException e) {
            return false;
        }
    }

    public static String normalize(String s) {
        if (s == null) return "";
        return s.replaceAll("\\s+", " ").trim();
    }

    public synchronized List<LogEntry> clickLog() { return new ArrayList<>(clickLog); }

    public synchronized String lastScreen(String source) {
        return SRC_APP.equals(source) ? lastScreenApp : lastScreenWeb;
    }
}
