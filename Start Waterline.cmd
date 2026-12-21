@echo off
cd /d "%~dp0"
python -c "import urllib.request as u,webbrowser; r=u.urlopen('http://127.0.0.1:8765/',timeout=2); assert b'Waterline' in r.read(); webbrowser.open('http://127.0.0.1:8765/')" 2>nul
if not errorlevel 1 exit /b
python dashboard.py --open
if errorlevel 1 pause
