# Vokabelsperre

Android-App, die andere Apps sperrt, bis du heute eine einstellbare Anzahl Vokabeln in Phase6 gelernt hast.

## Installation

1. `Vokabelsperre.apk` aufs Handy laden und öffnen. Android fragt, ob die Installation aus dieser Quelle erlaubt ist: zulassen.
2. In der App auf **Bedienungshilfe einschalten** tippen und „Vokabelsperre“ aktivieren.
   - Ab Android 13 ist der Schalter bei selbst installierten Apps zunächst gesperrt („Eingeschränkte Einstellung“).
     Dann: Android-Einstellungen → Apps → Vokabelsperre → Menü (⋮) oben rechts → **Eingeschränkte Einstellungen zulassen**, danach erneut versuchen.
     Je nach Hersteller kann der Weg etwas anders heißen.

## Einrichtung der Erkennung

Phase6 bietet keine offizielle Schnittstelle. Die App liest deshalb mit, was in Phase6 auf dem Bildschirm steht und was du antippst:

- **A – Phase6-App:** über die Bedienungshilfe.
- **B – Phase6-Webseite:** über „Phase6 im Web lernen“ in dieser App. Du meldest dich dort selbst an.

Welche Buttons zählen, legst du einmal fest:

1. Ein paar Vokabeln in Phase6 lernen (App oder Web).
2. In der Vokabelsperre **Erkennung einrichten** öffnen.
3. Bei den Antwort-Buttons auf **Neu** bzw. **Wiederholung** tippen.

Alternativ kann pro Kategorie eine angezeigte Zahl abgelesen werden (Einstellungen → „Fällig“-Zahl oder „Heute gelernt“-Zahl, mit Suchmuster).

## Einstellungen

- Tagesziel (Standard 50)
- Was zählt: neue Vokabeln, Wiederholungen oder beides zusammen
- Quellen A und B einzeln an/aus
- Weitere erlaubte Apps
- Optionale PIN: schützt die Einstellungen und erlaubt eine Notfall-Entsperrung für den Tag

Immer erlaubt: Phase6, Vokabelsperre, Startbildschirm, Telefon/Notruf, Tastatur (und optional die Android-Einstellungen).

## Grenzen

- Ändert Phase6 seine Oberfläche, müssen die Buttons evtl. neu zugeordnet werden.
- Wer die Bedienungshilfe abschaltet oder die App deinstalliert, umgeht die Sperre.
- Die Phase6-App wird am Paketnamen erkannt (enthält „phase6“).

## Bauen

```
cd vokabelsperre
./gradlew assembleDebug
```
APK: `app/build/outputs/apk/debug/app-debug.apk`. Signiert mit dem Schlüssel `app/vokabelsperre.keystore` (nur für privaten Gebrauch), damit neue Versionen als Update installiert werden können.
