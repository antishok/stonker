@echo off
setlocal
cd /d "%~dp0"
if not exist scanner-bridge.exe (echo Missing scanner-bridge.exe & pause & exit /b 1)
reg add "HKCU\Software\Mozilla\NativeMessagingHosts\stonker_scanner" /ve /t REG_SZ /d "%~dp0stonker_scanner.json" /f
pause
