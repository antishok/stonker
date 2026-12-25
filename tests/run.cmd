@echo off
setlocal
cd /d "%~dp0.."
where zig >nul 2>&1 || (echo Install Zig 0.14.1 and add zig.exe to PATH. & exit /b 1)
if not exist build\tests mkdir build\tests
for %%T in (tests\*_tests.cpp) do (
    echo Running %%~nT
    zig c++ -std=c++17 -Isrc "%%T" -o "build\tests\%%~nT.exe" || exit /b 1
    "build\tests\%%~nT.exe" || exit /b 1
)
