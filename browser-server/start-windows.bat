@echo off
rem CYD Remote-Browser starten (Windows). Beim ersten Mal wird alles installiert.
cd /d "%~dp0"
py -m pip install -r requirements.txt
py -m playwright install chromium
py cyd_browser.py
pause
