@echo off
title LoRa Dashboard - Node A Receiver (COM8)
cd /d "%~dp0"
python dashboard.py --port COM8 --web 8765
pause
