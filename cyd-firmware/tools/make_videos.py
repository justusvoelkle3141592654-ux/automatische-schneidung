#!/usr/bin/env python3
"""Videos fuer die CYD-Videos-App erzeugen.

Format: MJPEG = einfach aneinandergehaengte Baseline-JPEGs, 256x144, 12 Bilder/s.
Der CYD streamt die Datei und zeigt Bild fuer Bild an.

  python3 tools/make_videos.py anim  <ausgabeordner>   # die 3 eingebauten Animationen
  python3 tools/make_videos.py eigene <mp4-ordner> <ausgabeordner>
      # wandelt eigene .mp4/.mov/.webm per ffmpeg um (max. 90 s, ohne Ton)
      # und traegt sie in list.json ein

list.json: {"videos":[{"titel","datei","bild","fps","frames","info"}]}
"""
import io, json, math, os, random, subprocess, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 256, 144
SS = 2  # Supersampling fuer glatte Kanten
FPS = 12
QUALITY = 72
FONT_DIRS = ["/usr/share/fonts/opentype/inter", "/usr/share/fonts/truetype/dejavu"]


def font(size, bold=True):
    for name in (["Inter-Bold.otf", "DejaVuSans-Bold.ttf"] if bold else ["Inter-Medium.otf", "DejaVuSans.ttf"]):
        for d in FONT_DIRS:
            p = os.path.join(d, name)
            if os.path.exists(p):
                return ImageFont.truetype(p, size * SS)
    return ImageFont.load_default()


def jpeg(img):
    b = io.BytesIO()
    img.convert("RGB").save(b, "JPEG", quality=QUALITY, optimize=False, progressive=False, subsampling=2)
    return b.getvalue()


def canvas():
    return Image.new("RGB", (W * SS, H * SS))


def finish(img):
    return img.resize((W, H), Image.LANCZOS)


def vgrad(d, top, bot, y0=0, y1=H):
    for y in range(y0 * SS, y1 * SS):
        t = (y - y0 * SS) / max(1, (y1 - y0) * SS - 1)
        d.line([(0, y), (W * SS, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip(top, bot)))


def ease(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def S(v):
    return v * SS


# ───────────────────────────── 1) Der CYD stellt sich vor
APPS = [("Nachrichten", (255, 94, 98)), ("Wetter", (70, 160, 255)), ("Sprit", (255, 170, 60)),
        ("Notizen", (255, 214, 80)), ("Uhr", (80, 220, 170)), ("Spiele", (90, 220, 110)),
        ("Quiz", (255, 140, 90)), ("Videos", (190, 110, 255))]


def draw_cyd(d, cx, cy, sc, t, wave):
    """Kleine Figur: gelbe Platine mit Bildschirm-Gesicht."""
    w, h = 70 * sc, 52 * sc
    x0, y0 = cx - w / 2, cy - h / 2
    d.rounded_rectangle([S(x0), S(y0), S(x0 + w), S(y0 + h)], radius=S(6 * sc), fill=(240, 196, 40))
    d.rounded_rectangle([S(x0 + 5 * sc), S(y0 + 5 * sc), S(x0 + w - 12 * sc), S(y0 + h - 5 * sc)],
                        radius=S(3 * sc), fill=(18, 26, 48))
    # Augen (blinzeln)
    blink = (t % 3.0) > 2.85
    ex = [cx - 13 * sc, cx + 7 * sc]
    for x in ex:
        if blink:
            d.line([S(x - 4 * sc), S(cy - 6 * sc), S(x + 4 * sc), S(cy - 6 * sc)], fill=(120, 200, 255), width=S(2))
        else:
            d.ellipse([S(x - 4 * sc), S(cy - 11 * sc), S(x + 4 * sc), S(cy - 1 * sc)], fill=(120, 200, 255))
    # Laecheln
    d.arc([S(cx - 14 * sc), S(cy - 6 * sc), S(cx + 8 * sc), S(cy + 12 * sc)], 20, 160, fill=(120, 200, 255), width=S(2))
    # Beinchen
    for x in (cx - 18 * sc, cx + 12 * sc):
        d.rectangle([S(x), S(y0 + h), S(x + 6 * sc), S(y0 + h + 10 * sc)], fill=(200, 160, 30))
    # winkender Arm
    a = math.sin(t * 8) * 0.5 if wave else 0.2
    ax, ay = x0 + w, cy - 6 * sc
    ex2, ey2 = ax + math.cos(-0.9 + a) * 22 * sc, ay + math.sin(-0.9 + a) * 22 * sc
    d.line([S(ax), S(ay), S(ex2), S(ey2)], fill=(200, 160, 30), width=int(S(4 * sc)))
    d.ellipse([S(ex2 - 4 * sc), S(ey2 - 4 * sc), S(ex2 + 4 * sc), S(ey2 + 4 * sc)], fill=(240, 196, 40))


def text_c(d, y, s, f, fill):
    tw = d.textlength(s, font=f)
    d.text(((W * SS - tw) / 2, S(y)), s, font=f, fill=fill)


def frame_intro(i, n):
    t = i / FPS
    img = canvas()
    d = ImageDraw.Draw(img)
    vgrad(d, (16, 24, 52), (34, 20, 70))
    # Hintergrund-Lichtpunkte
    rnd = random.Random(3)
    for k in range(30):
        x = (rnd.random() * W + t * (4 + k % 5)) % W
        y = rnd.random() * H
        r = 0.8 + (k % 3) * 0.5
        c = 60 + int(40 * (0.5 + 0.5 * math.sin(t * 2 + k)))
        d.ellipse([S(x - r), S(y - r), S(x + r), S(y + r)], fill=(c, c, c + 60))
    fb, fm = font(18), font(11, False)
    if t < 6:  # Begruessung
        p = ease(t / 1.2)
        draw_cyd(d, W / 2, 62 + (1 - p) * 90, 1.0, t, t > 1.2)
        if t > 1.4:
            text_c(d, 104, "Hallo! Ich bin dein CYD", fb, (255, 255, 255))
        if t > 2.6:
            text_c(d, 126, "Ein kleiner Computer mit Touch-Bildschirm", fm, (170, 185, 220))
    elif t < 15:  # Apps fliegen herein
        lt = t - 6
        draw_cyd(d, 30, 21, 0.5, t, False)
        text_c(d, 8, "Das kann ich:", font(15), (255, 255, 255))
        for k, (name, c) in enumerate(APPS):
            st = k * 0.7
            p = ease((lt - st) / 0.6)
            if p <= 0:
                continue
            col, row = k % 4, k // 4
            cx = 40 + col * 59
            cy = 58 + row * 46
            cx += (1 - p) * 200
            r = 15 * (0.6 + 0.4 * p)
            d.rounded_rectangle([S(cx - r), S(cy - r), S(cx + r), S(cy + r)], radius=S(6), fill=c)
            d.rounded_rectangle([S(cx - r * 0.45), S(cy - r * 0.45), S(cx + r * 0.45), S(cy + r * 0.45)],
                                radius=S(2), outline=(255, 255, 255), width=S(2))
            f = font(9, False)
            tw = d.textlength(name, font=f)
            d.text((S(cx) - tw / 2, S(cy + r + 2)), name, font=f, fill=(225, 230, 245))
    else:  # Abschluss
        lt = t - 15
        p = ease(lt / 0.8)
        draw_cyd(d, W / 2, 58, 1.0 + 0.08 * math.sin(lt * 6), t, True)
        if lt > 0.6:
            text_c(d, 102, "Viel Spaß mit mir!", fb, (255, 214, 80))
        # Konfetti
        rnd = random.Random(9)
        for k in range(60):
            x0 = rnd.random() * W
            sp = 30 + rnd.random() * 50
            y = -10 + (lt * sp + rnd.random() * 40) % (H + 20)
            x = x0 + math.sin(lt * 3 + k) * 6
            c = APPS[k % len(APPS)][1]
            d.rectangle([S(x), S(y), S(x + 3), S(y + 5)], fill=c)
    return finish(img)


# ───────────────────────────── 2) Sternenflug
def frame_space(i, n):
    t = i / FPS
    img = canvas()
    d = ImageDraw.Draw(img)
    vgrad(d, (4, 6, 20), (12, 10, 40))
    rnd = random.Random(1)
    cx, cy = W / 2, H / 2
    speed = 0.25 + 0.75 * ease((t - 12) / 3) if t > 12 else 0.25
    for k in range(160):
        a = rnd.random() * math.tau
        z0 = rnd.random()
        z = (z0 - t * speed * 0.35) % 1.0 + 0.02
        r = 8 / z
        x, y = cx + math.cos(a) * r * 6, cy + math.sin(a) * r * 4
        z2 = z + 0.02 + speed * 0.05
        r2 = 8 / z2
        x2, y2 = cx + math.cos(a) * r2 * 6, cy + math.sin(a) * r2 * 4
        b = int(255 * min(1, (1 - z) * 1.3))
        d.line([S(x2), S(y2), S(x), S(y)], fill=(b, b, min(255, b + 30)), width=int(S(1 + (z < 0.3))))
    # Planet mit Ring zieht vorbei
    if t < 13:
        px = 300 - t * 22
        py = 60 + math.sin(t * 0.4) * 6
        pr = 30
        for k in range(pr, 0, -1):
            f = k / pr
            c = (int(240 - 120 * f), int(140 - 60 * f), int(80 + 40 * f))
            d.ellipse([S(px - k - (pr - k) * 0.3), S(py - k - (pr - k) * 0.3),
                       S(px + k - (pr - k) * 0.3), S(py + k - (pr - k) * 0.3)], fill=c)
        d.ellipse([S(px - 50), S(py - 9), S(px + 50), S(py + 9)], outline=(230, 200, 150), width=S(2))
    # Rakete
    rx = 60 + math.sin(t * 1.3) * 10
    ry = 100 + math.sin(t * 2.1) * 6
    d.polygon([(S(rx + 26), S(ry)), (S(rx + 8), S(ry - 7)), (S(rx - 10), S(ry - 7)),
               (S(rx - 10), S(ry + 7)), (S(rx + 8), S(ry + 7))], fill=(230, 235, 245))
    d.polygon([(S(rx - 4), S(ry - 7)), (S(rx - 14), S(ry - 15)), (S(rx - 10), S(ry - 7))], fill=(255, 84, 96))
    d.polygon([(S(rx - 4), S(ry + 7)), (S(rx - 14), S(ry + 15)), (S(rx - 10), S(ry + 7))], fill=(255, 84, 96))
    d.ellipse([S(rx + 4), S(ry - 4), S(rx + 12), S(ry + 4)], fill=(82, 140, 255))
    fl = 10 + 6 * math.sin(t * 30) + speed * 14
    d.polygon([(S(rx - 10), S(ry - 5)), (S(rx - 10 - fl), S(ry)), (S(rx - 10), S(ry + 5))], fill=(255, 176, 46))
    d.polygon([(S(rx - 10), S(ry - 2.5)), (S(rx - 10 - fl * 0.55), S(ry)), (S(rx - 10), S(ry + 2.5))],
              fill=(255, 245, 200))
    if t > 16.5:
        text_c(d, 58, "Lichtgeschwindigkeit!", font(16), (255, 255, 255))
    return finish(img)


# ───────────────────────────── 3) Aquarium
def frame_aqua(i, n):
    t = i / FPS
    img = canvas()
    d = ImageDraw.Draw(img)
    vgrad(d, (20, 120, 190), (6, 30, 70))
    # Lichtstrahlen
    ov = Image.new("RGBA", img.size, (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    for k in range(5):
        x = 30 + k * 55 + math.sin(t * 0.6 + k) * 12
        od.polygon([(S(x), 0), (S(x + 16), 0), (S(x + 50), S(H)), (S(x + 20), S(H))], fill=(255, 255, 255, 22))
    img.paste(ov, (0, 0), ov)
    d = ImageDraw.Draw(img)
    # Sand
    d.rectangle([0, S(128), S(W), S(H)], fill=(196, 170, 110))
    for x in range(0, W, 3):
        d.point((S(x), S(129 + (x * 7) % 9)), fill=(170, 145, 90))
    # Seegras
    for k, x0 in enumerate((20, 34, 200, 214, 236)):
        pts = []
        for s in range(9):
            y = 130 - s * 8
            x = x0 + math.sin(t * 1.5 + s * 0.5 + k) * s * 1.1
            pts.append((S(x), S(y)))
        d.line(pts, fill=(40, 160, 80), width=S(4), joint="curve")
    # Fische
    rnd = random.Random(5)
    fishes = [((255, 140, 40), 1), ((255, 214, 80), -1), ((82, 160, 255), 1), ((255, 100, 160), -1), ((120, 230, 160), 1)]
    for k, (c, dirn) in enumerate(fishes):
        sp = 14 + rnd.random() * 14
        sz = 7 + rnd.random() * 6
        y = 25 + k * 20 + math.sin(t * 1.2 + k) * 5
        x = ((t * sp + k * 70) % (W + 60)) - 30
        if dirn < 0:
            x = W - x
        wag = math.sin(t * 10 + k) * 3
        bx0, bx1 = x - sz * 1.4, x + sz * 1.4
        d.ellipse([S(bx0), S(y - sz), S(bx1), S(y + sz)], fill=c)
        tail_x = bx0 if dirn > 0 else bx1
        tx = tail_x - dirn * sz * 1.1
        d.polygon([(S(tail_x + dirn * 2), S(y)), (S(tx), S(y - sz + wag)), (S(tx), S(y + sz + wag))], fill=c)
        ex = x + dirn * sz * 0.7
        d.ellipse([S(ex - 2), S(y - 3), S(ex + 2), S(y + 1)], fill=(255, 255, 255))
        d.ellipse([S(ex - 1), S(y - 2), S(ex + 1), S(y)], fill=(0, 0, 0))
        d.line([S(x - dirn * 2), S(y - sz * 0.7), S(x - dirn * 2), S(y + sz * 0.7)], fill=tuple(max(0, v - 50) for v in c), width=S(1))
    # Blasen
    rnd = random.Random(8)
    for k in range(22):
        x0 = 60 + rnd.random() * 140
        sp = 15 + rnd.random() * 20
        y = 130 - ((t * sp + rnd.random() * 140) % 140)
        x = x0 + math.sin(t * 3 + k) * 3
        r = 1.5 + (k % 3)
        d.ellipse([S(x - r), S(y - r), S(x + r), S(y + r)], outline=(220, 240, 255), width=S(1))
    return finish(img)


ANIMS = [
    ("Der CYD stellt sich vor", "cyd_intro", frame_intro, 20, "Animation · 20 s"),
    ("Sternenflug", "sternenflug", frame_space, 20, "Animation · 20 s"),
    ("Aquarium", "aquarium", frame_aqua, 24, "Animation · 24 s"),
]


def load_list(out):
    p = os.path.join(out, "list.json")
    if os.path.exists(p):
        return json.load(open(p, encoding="utf-8"))
    return {"videos": []}


def save_list(out, lst):
    with open(os.path.join(out, "list.json"), "w", encoding="utf-8") as f:
        json.dump(lst, f, ensure_ascii=False, indent=1)


def poster(img, path):
    img.resize((96, 54), Image.LANCZOS).convert("RGB").save(path, "JPEG", quality=80, progressive=False)


def make_anims(out):
    os.makedirs(out, exist_ok=True)
    lst = {"videos": []}
    for title, name, fn, secs, info in ANIMS:
        n = secs * FPS
        with open(os.path.join(out, name + ".mjpeg"), "wb") as f:
            for i in range(n):
                img = fn(i, n)
                f.write(jpeg(img))
                if i == int(n * 0.4):
                    poster(img, os.path.join(out, name + ".jpg"))
        lst["videos"].append({"titel": title, "datei": name + ".mjpeg", "bild": name + ".jpg",
                              "fps": FPS, "frames": n, "info": info})
        print("fertig:", name, n, "Bilder")
    save_list(out, lst)


def make_own(src, out):
    lst = load_list(out)
    known = {v["datei"] for v in lst["videos"]}
    if not os.path.isdir(src):
        return
    for fn in sorted(os.listdir(src)):
        base, ext = os.path.splitext(fn)
        if ext.lower() not in (".mp4", ".mov", ".webm", ".mkv", ".avi"):
            continue
        safe = "".join(c if c.isalnum() else "_" for c in base.lower())[:40]
        dst = safe + ".mjpeg"
        vf = (f"fps={FPS},scale={W}:{H}:force_original_aspect_ratio=decrease,"
              f"pad={W}:{H}:(ow-iw)/2:(oh-ih)/2:color=black,format=yuvj420p")
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", os.path.join(src, fn), "-t", "90", "-an",
                        "-vf", vf, "-q:v", "6", "-f", "mjpeg", os.path.join(out, dst)], check=True)
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-ss", "2", "-i", os.path.join(src, fn), "-frames:v", "1",
                        "-vf", "scale=96:54:force_original_aspect_ratio=increase,crop=96:54,format=yuvj420p",
                        os.path.join(out, safe + ".jpg")], check=True)
        data = open(os.path.join(out, dst), "rb").read()
        frames = data.count(b"\xff\xd9")
        entry = {"titel": base.replace("_", " "), "datei": dst, "bild": safe + ".jpg", "fps": FPS,
                 "frames": frames, "info": f"Eigenes Video · {frames // FPS} s"}
        lst["videos"] = [v for v in lst["videos"] if v["datei"] != dst] + [entry]
        print("umgewandelt:", fn, "->", dst, frames, "Bilder")
    save_list(out, lst)


if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "anim":
        make_anims(sys.argv[2])
    elif len(sys.argv) >= 4 and sys.argv[1] == "eigene":
        make_own(sys.argv[2], sys.argv[3])
    else:
        print(__doc__)
