#!/usr/bin/env python3
"""Packt die Begleit-App (web/app/index.html) gzip-komprimiert in src/webapp.h,
damit der CYD sie unter http://cyd.local ausliefern kann."""
import gzip, os, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = os.path.join(root, "..", "web", "app", "index.html")
dst = os.path.join(root, "src", "webapp.h")
data = gzip.compress(open(src, "rb").read(), 9, mtime=0)
out = ["// Automatisch erzeugt von tools/embed_webapp.py – nicht von Hand bearbeiten",
       "#pragma once", "#include <stdint.h>", "#include <stddef.h>",
       f"static const size_t WEBAPP_GZ_LEN = {len(data)};",
       "static const uint8_t WEBAPP_GZ[] PROGMEM = {"]
for i in range(0, len(data), 24):
    out.append("  " + ",".join(str(b) for b in data[i:i + 24]) + ",")
out.append("};")
open(dst, "w").write("\n".join(out) + "\n")
print(f"webapp.h: {len(data)} Bytes (gzip)")
