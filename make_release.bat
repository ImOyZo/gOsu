@echo off
setlocal enableextensions

rem Packs the game into release\gOsu-windows.zip, ready to share. Run build_unity.bat first.
rem Personal files (scores, settings, own songs, screenshots) are left out.

set NAME=gOsu
set FULLPATH=%~dp0
set EXE=%FULLPATH%Windows Release\McEngine.exe
set DIR=%FULLPATH%release\%NAME%
set ZIP=%FULLPATH%release\%NAME%-windows.zip

if not exist "%EXE%" (
	echo McEngine.exe is missing. Run build_unity.bat first.
	goto FAILED
)
for %%i in ("%EXE%") do echo Using McEngine.exe from %%~ti

rem the exe needs a few DLLs of the compiler, take them from the g++ which is used for building
set GCCDIR=
for /f "delims=" %%i in ('where g++ 2^>nul') do if not defined GCCDIR set GCCDIR=%%~dpi
if not defined GCCDIR (
	echo g++ was not found. Add its bin folder to PATH, e.g. C:\mingw32\bin
	goto FAILED
)

if exist "%DIR%" rmdir /s /q "%DIR%"
if exist "%DIR%" (
	echo Could not delete the old "%DIR%", is the game running from there?
	goto FAILED
)
if exist "%ZIP%" del /q "%ZIP%"

echo Copying files ...
robocopy "%FULLPATH%build" "%DIR%" /E /XD maps screenshots exports /XF *.db *.backup osu.cfg *.so *.so.* *.dylib *_old.dll *_new.dll /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 goto COPY_FAILED
for %%i in (maps screenshots exports) do mkdir "%DIR%\%%i" & type nul > "%DIR%\%%i\%%i.folder"

for %%i in ("%EXE%" "%GCCDIR%libatomic-1.dll" "%GCCDIR%libgcc_s_dw2-1.dll" "%GCCDIR%libstdc++-6.dll" "%GCCDIR%libwinpthread-1.dll" "%FULLPATH%README.md" "%FULLPATH%LICENSE.McOsu" "%FULLPATH%LICENSE.McEngine") do (
	copy /y %%i "%DIR%\" >nul || goto COPY_FAILED
)

echo Creating zip ...
powershell -NoProfile -Command "$ErrorActionPreference = 'Stop'; Compress-Archive -LiteralPath $env:DIR -DestinationPath $env:ZIP"
if errorlevel 1 goto FAILED
if not exist "%ZIP%" goto FAILED

echo [92mCreated %ZIP%[0m
echo McOsu is under the GPL v3: push the source code of this build before you share it.
if /i "%comspec% /c ``%~0` `" equ "%cmdcmdline:"=`%" pause
exit /b 0

:COPY_FAILED
echo Could not copy all files.

:FAILED
echo [91mRelease failed.[0m
if /i "%comspec% /c ``%~0` `" equ "%cmdcmdline:"=`%" pause
exit /b 1
