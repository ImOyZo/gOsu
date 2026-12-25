@echo off
rem Builds rating.exe, the rating prototype. Needs the same g++ as the game.
setlocal
cd /d "%~dp0"
g++ -std=c++11 -O2 -Wall -Wno-sign-compare -Wno-reorder -Ishim -I..\..\src\App\Osu -I..\..\src\Util -o rating.exe main.cpp ..\..\src\App\Osu\OsuSliderCurves.cpp -static -s -lshell32
if errorlevel 1 exit /b 1
echo Built rating.exe
