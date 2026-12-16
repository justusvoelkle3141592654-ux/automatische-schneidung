#!/usr/bin/env python3
"""CYD Remote-Browser – Server fuer einen PC / Raspberry Pi im Heimnetz.

Hier laeuft ein echter Chrome (ueber Playwright, unsichtbar). Der CYD holt sich
fortlaufend ein kleines JPEG-Bild der Seite und schickt Tipper, Wischer und
Tastatureingaben zurueck. So laufen Google und alle Webseiten auf dem PC,
der CYD zeigt nur das Bild an.

Start:   python3 cyd_browser.py            (Port 8090)
         python3 cyd_browser.py --port 9000

Der CYD findet den Server automatisch (mDNS "_cydbrowser._tcp"), wenn das
Paket "zeroconf" installiert ist. Sonst die Adresse (z.B. 192.168.178.20:8090)
in der Begleit-App unter "Gerät" eintragen.

Hinweis: Jeder im Heimnetz kann diesen Server bedienen. Nicht im Internet
freigeben. Alles, was du auf dem CYD aufrufst oder eingibst, laeuft ueber
diesen PC.
"""
import argparse
import hashlib
import json
import os
import socket
import sys
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer

try:
    from playwright.sync_api import sync_playwright
except ImportError:
    print("Playwright fehlt. Bitte zuerst ausfuehren:\n"
          "  pip install playwright zeroconf\n  python -m playwright install chromium")
    sys.exit(1)

HOME = "https://www.google.com/"
UA = ("Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 "
      "(KHTML, like Gecko) Chrome/131.0 Mobile Safari/537.36")


class Browser:
    def __init__(self, width, height, profile, chrome=None, home=HOME):
        self.pw = sync_playwright().start()
        # dauerhaftes Profil: Cookies (z.B. Google-Zustimmung) bleiben erhalten
        self.ctx = self.pw.chromium.launch_persistent_context(
            profile, headless=True, viewport={"width": width, "height": height},
            device_scale_factor=1, is_mobile=True, has_touch=True, user_agent=UA,
            locale="de-DE", timezone_id="Europe/Berlin", executable_path=chrome)
        self.page = self.ctx.pages[0] if self.ctx.pages else self.ctx.new_page()
        self.ctx.on("page", self._new_page)  # neue Tabs im selben Fenster zeigen
        self.size = (width, height)
        self.last_hash = None
        self.home = home
        self.go(home)

    def _new_page(self, p):
        self.page = p

    def resize(self, w, h):
        if (w, h) != self.size and 100 <= w <= 800 and 80 <= h <= 600:
            self.size = (w, h)
            self.page.set_viewport_size({"width": w, "height": h})

    def go(self, q):
        q = q.strip()
        if not q:
            q = HOME
        looks_like_url = q.startswith(("http://", "https://")) or (" " not in q and "." in q)
        url = q if q.startswith(("http://", "https://")) else ("https://" + q if looks_like_url else
              "https://www.google.com/search?hl=de&q=" + urllib.parse.quote_plus(q))
        try:
            self.page.goto(url, wait_until="domcontentloaded", timeout=15000)
        except Exception as e:
            print("Laden fehlgeschlagen:", e)
        self.settle()

    def settle(self, ms=350):
        try:
            self.page.wait_for_load_state("domcontentloaded", timeout=3000)
        except Exception:
            pass
        self.page.wait_for_timeout(ms)
        self.last_hash = None  # naechstes Bild auf jeden Fall senden

    def frame(self, quality, force):
        try:
            jpg = self.page.screenshot(type="jpeg", quality=quality, timeout=5000)
            # der CYD hat wenig Speicher: zu grosse Bilder mit weniger Qualitaet neu machen
            while len(jpg) > 38000 and quality > 20:
                quality = max(20, quality - 15)
                jpg = self.page.screenshot(type="jpeg", quality=quality, timeout=5000)
        except Exception:
            return None
        h = hashlib.md5(jpg).digest()
        if not force and h == self.last_hash:
            return b""
        self.last_hash = h
        return jpg

    def info(self):
        try:
            return {"url": self.page.url, "title": self.page.title()}
        except Exception:
            return {"url": "", "title": ""}


def make_handler(br):
    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def send(self, code, body=b"", ctype="text/plain"):
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("Access-Control-Allow-Origin", "*")
            self.end_headers()
            if body:
                self.wfile.write(body)

        def do_GET(self):
            u = urllib.parse.urlparse(self.path)
            a = {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}
            num = lambda k, d=0: int(float(a.get(k, d)))
            p = br.page
            try:
                if u.path == "/frame":
                    br.resize(num("w", br.size[0]), num("h", br.size[1]))
                    jpg = br.frame(max(20, min(90, num("q", 55))), a.get("force") == "1")
                    if jpg is None:
                        return self.send(500)
                    return self.send(204) if jpg == b"" else self.send(200, jpg, "image/jpeg")
                if u.path == "/tap":
                    p.mouse.click(num("x"), num("y"))
                    br.settle(400)
                elif u.path == "/scroll":
                    p.mouse.move(br.size[0] // 2, br.size[1] // 2)
                    p.mouse.wheel(0, num("dy"))
                    br.settle(150)
                elif u.path == "/type":
                    p.keyboard.type(a.get("t", ""))
                    br.settle(80)
                elif u.path == "/key":
                    k = a.get("k", "")
                    if k in ("Enter", "Backspace", "Tab", "Escape", "ArrowDown", "ArrowUp"):
                        p.keyboard.press(k)
                    br.settle(300 if k == "Enter" else 80)
                elif u.path == "/go":
                    br.go(a.get("q", ""))
                elif u.path == "/back":
                    p.go_back(timeout=10000)
                    br.settle()
                elif u.path == "/fwd":
                    p.go_forward(timeout=10000)
                    br.settle()
                elif u.path == "/reload":
                    p.reload(timeout=15000)
                    br.settle()
                elif u.path == "/home":
                    br.go(br.home)
                elif u.path == "/info":
                    return self.send(200, json.dumps(br.info()).encode(), "application/json")
                elif u.path == "/":
                    return self.send(200, "CYD Remote-Browser laeuft.\n".encode())
                else:
                    return self.send(404)
            except Exception as e:
                print("Fehler:", e)
            self.send(200, b"ok")

    return H


def local_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.168.0.1", 9))
        return s.getsockname()[0]
    except Exception:
        return "127.0.0.1"
    finally:
        s.close()


def advertise(port):
    try:
        from zeroconf import ServiceInfo, Zeroconf
    except ImportError:
        print("(zeroconf nicht installiert – der CYD findet den Server dann nicht automatisch)")
        return None
    ip = local_ip()
    info = ServiceInfo("_cydbrowser._tcp.local.", "CYD Browser._cydbrowser._tcp.local.",
                       addresses=[socket.inet_aton(ip)], port=port, server=socket.gethostname() + ".local.")
    try:
        zc = Zeroconf()
        zc.register_service(info)
        return zc
    except Exception as e:
        print(f"(Automatische Erkennung nicht möglich: {e} – Adresse am CYD eintippen)")
        return None


def main():
    ap = argparse.ArgumentParser(description="CYD Remote-Browser")
    ap.add_argument("--port", type=int, default=8090)
    ap.add_argument("--width", type=int, default=320)
    ap.add_argument("--height", type=int, default=210)
    ap.add_argument("--chrome", help="Pfad zu einem vorhandenen Chrome/Chromium (optional)")
    ap.add_argument("--home", default=HOME, help="Startseite")
    args = ap.parse_args()
    profile = os.path.join(os.path.dirname(os.path.abspath(__file__)), "profil")
    print("Starte Chrome ...")
    br = Browser(args.width, args.height, profile, args.chrome, args.home)
    zc = advertise(args.port)
    print(f"CYD Remote-Browser bereit: http://{local_ip()}:{args.port}  (Strg+C beendet)")
    srv = HTTPServer(("0.0.0.0", args.port), make_handler(br))
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        if zc:
            zc.close()
        br.ctx.close()
        br.pw.stop()


if __name__ == "__main__":
    main()
