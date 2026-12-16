#!/bin/sh
# CYD Remote-Browser starten (Linux, Raspberry Pi, macOS). Beim ersten Mal wird alles installiert.
cd "$(dirname "$0")"
[ -d venv ] || python3 -m venv venv
. venv/bin/activate
pip install -q -r requirements.txt
python -m playwright install chromium
python cyd_browser.py "$@"
