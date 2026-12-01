@echo off
setlocal EnableExtensions EnableDelayedExpansion

set "ROOT=%~dp0"
set "CHILD=cde_sm4.bat"
set "EXE1=srec2bin.exe"
set "EXE2=setNameRX63N.exe"
set "LOG=%ROOT%master_log.txt"

echo ==== START %DATE% %TIME% ==== > "%LOG%"
echo ROOT=%ROOT%>>"%LOG%"

rem ===== Zeitstempel + Zielordner für gesammelte Firmwares =====
for /f %%a in ('wmic os get LocalDateTime ^| find "."') do set "DTS=%%a"
set "RUNSTAMP=%DTS:~0,14%"

set "YYYY=%DTS:~0,4%"
set "MM=%DTS:~4,2%"
set "DD=%DTS:~6,2%"
set "HH=%DTS:~8,2%"
set "MIN=%DTS:~10,2%"

rem set "COLLECTDIR=%ROOT%Firmwares_%YYYY%_%MM%_%DD%_%HH%_%MIN%"
set "COLLECTDIR=%ROOT%Firmwares

mkdir "%COLLECTDIR%" >nul 2>&1

echo RUNSTAMP=%RUNSTAMP%>>"%LOG%"
echo Sammelordner=%COLLECTDIR%>>"%LOG%"

rem Sicherheitschecks
if not exist "%ROOT%%CHILD%" (
  echo FEHLER: %CHILD% fehlt im Root: %ROOT%>>"%LOG%"
  echo FEHLER: %CHILD% fehlt im Root.
  pause
  exit /b 1
)
if not exist "%ROOT%%EXE1%" (
  echo FEHLER: %EXE1% fehlt im Root.>>"%LOG%"
  echo FEHLER: %EXE1% fehlt im Root.
  pause
  exit /b 1
)
if not exist "%ROOT%%EXE2%" (
  echo FEHLER: %EXE2% fehlt im Root.>>"%LOG%"
  echo FEHLER: %EXE2% fehlt im Root.
  pause
  exit /b 1
)

echo Suche 1 Ebene tief nach Unterordnern mit SM4.mot...>>"%LOG%"
echo Suche 1 Ebene tief nach Unterordnern mit SM4.mot...

set /a FOUND=0

for /d %%D in ("%ROOT%*") do (
  if exist "%%~fD\SM4.mot" (
    set /a FOUND+=1
    call :process "%%~fD"
  )
)

if %FOUND%==0 (
  echo Keine Unterordner mit SM4.mot gefunden.>>"%LOG%"
  echo Keine Unterordner mit SM4.mot gefunden.
) else (
  echo Gefundene Unterordner mit SM4.mot: !FOUND!>>"%LOG%"
  echo Gefundene Unterordner mit SM4.mot: !FOUND!
)

echo ==== ENDE %DATE% %TIME% ==== >> "%LOG%"
echo Fertig. Log: %LOG%
pause
exit /b 0


:process
set "TARGETDIR=%~1"
echo ------------------------------------------->>"%LOG%"
echo Zielordner: %TARGETDIR%>>"%LOG%"

rem Dateien rüberkopieren (mit voll qualifiziertem Ziel)
copy /y "%ROOT%%CHILD%" "%TARGETDIR%\%CHILD%" >>"%LOG%" 2>&1
if errorlevel 1 ( echo FEHLER: Copy %CHILD% fehlgeschlagen>>"%LOG%" & exit /b 0 )

copy /y "%ROOT%%EXE1%"  "%TARGETDIR%\%EXE1%"  >>"%LOG%" 2>&1
if errorlevel 1 ( echo FEHLER: Copy %EXE1% fehlgeschlagen>>"%LOG%" & exit /b 0 )

copy /y "%ROOT%%EXE2%"  "%TARGETDIR%\%EXE2%"  >>"%LOG%" 2>&1
if errorlevel 1 ( echo FEHLER: Copy %EXE2% fehlgeschlagen>>"%LOG%" & exit /b 0 )

pushd "%TARGETDIR%" >>"%LOG%" 2>&1
if errorlevel 1 (
  echo FEHLER: pushd fehlgeschlagen: %TARGETDIR%>>"%LOG%"
  exit /b 0
)

echo Running in %CD%>>"%LOG%"

rem ===== Snapshot vorher =====
set "BEFORE=%TEMP%\fw_before_%RANDOM%.txt"
set "AFTER=%TEMP%\fw_after_%RANDOM%.txt"

dir /b *.cde *.mot 2>nul | sort > "%BEFORE%"
echo BEFORE_SNAPSHOT=%BEFORE%>>"%LOG%"

call "%CD%\%CHILD%" >>"%LOG%" 2>&1
set "RC=%errorlevel%"
echo ReturnCode=%RC%>>"%LOG%"

echo Ergebnisdateien:>>"%LOG%"
dir /b *.cde *.mot 2>nul >>"%LOG%"

rem ===== Snapshot nachher =====
dir /b *.cde *.mot 2>nul | sort > "%AFTER%"
echo AFTER_SNAPSHOT=%AFTER%>>"%LOG%"

rem ===== Nur neue Dateien (nachher aber nicht vorher) kopieren =====
for /f "usebackq delims=" %%N in (`findstr /v /x /g:"%BEFORE%" "%AFTER%"`) do (
    echo MOVED: %%N>>"%LOG%"
    move /y "%%N" "%COLLECTDIR%" >>"%LOG%" 2>&1
)

del /q "%BEFORE%" "%AFTER%" >nul 2>&1

del /q "%CD%\%CHILD%" "%CD%\%EXE1%" "%CD%\%EXE2%" >>"%LOG%" 2>&1

popd >>"%LOG%" 2>&1
exit /b 0
