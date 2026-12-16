# CYD Remote-Browser

Google und alle Webseiten auf dem CYD: Ein echter Chrome läuft unsichtbar auf
einem PC (oder Raspberry Pi) im Heimnetz. Der CYD bekommt nur Bilder der Seite
und schickt Tipper, Wischer und Tastatureingaben zurück.

## Starten

- **Windows:** `start-windows.bat` doppelklicken (Python 3 von python.org muss installiert sein).
- **Linux / Raspberry Pi / Mac:** `./start.sh`

Beim ersten Start wird Chrome für Playwright heruntergeladen (ca. 150 MB).
Danach steht im Fenster z. B. `bereit: http://192.168.178.20:8090`.

## Auf dem CYD

In der Begleit-App (http://cyd.local) unter **Gerät → PC-Browser** die Adresse
aus dem Fenster eintragen (z. B. `192.168.178.20:8090`). Danach die App
**Browser** öffnen – der CYD schaltet auf den echten Chrome um. Ohne PC läuft
der eingebaute Browser.

- Tippen = klicken, nach oben/unten wischen = scrollen
- Adressleiste antippen: Suchbegriff oder Adresse eingeben
- Tastatur-Knopf: Text in ein Eingabefeld der Seite tippen

## Gut zu wissen

- Der PC muss laufen, solange der Browser auf dem CYD benutzt wird.
- Etwa 3–8 Bilder pro Sekunde: gut zum Lesen und Suchen, nicht für Videos.
- Jeder im Heimnetz kann den Server bedienen – nicht ins Internet freigeben.
- Cookies (z. B. die Google-Zustimmung) bleiben im Ordner `profil` gespeichert.
