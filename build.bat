@echo off
mode con: cols=65 lines=12
title Building UG.exe...
g++ -std=c++20 -O3 -municode -mwindows Common.cpp Needle.cpp Clicker.cpp WarmUp.cpp Gear.cpp main.cpp -o UG.exe -luser32 -lgdi32 -ladvapi32 -lwinmm -lshell32 -lgdiplus -lole32 -luxtheme -ldwmapi -lcomctl32 -lshlwapi -ld3d11 -ldxgi -static
if errorlevel 1 (
    echo.
    pause
)