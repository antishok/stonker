@echo off
cd /d "%~dp0"
zig c++ -std=c++17 -target x86_64-windows-gnu -O2 -g0 -s -Wl,--subsystem,windows main.cpp -o market-recorder.exe -lwinhttp -luser32 -lgdi32 -lshell32 -lcrypt32 -lcomctl32
exit /b %errorlevel%
