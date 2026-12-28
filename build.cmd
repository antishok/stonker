@echo off
setlocal
cd /d "%~dp0"
where zig >nul 2>&1 || (echo Install Zig 0.14.1 and add zig.exe to PATH. & exit /b 1)
if not exist build mkdir build
zig c++ -std=c++17 -target x86_64-windows-gnu -O2 -s -Isrc tools\scanner\host.cpp -o tools\scanner\scanner-bridge.exe || exit /b 1
zig rc /I resources /fo build\stonker.res resources\stonker.rc || exit /b 1
zig c++ -std=c++17 -target x86_64-windows-gnu -O2 -g0 -s -Wl,--subsystem,windows -Isrc ^
    src\ui\window.cpp src\ui\controls.cpp src\ui\actions.cpp src\ui\settings.cpp src\ui\drawing.cpp src\ui\automation.cpp src\ui\help.cpp src\ui\recorder.cpp src\ui\status.cpp ^
    build\stonker.res -o stonker.exe -lws2_32 -lgdi32 -luser32 -lshell32 -ldwmapi -lversion -lole32 -luuid || exit /b 1
