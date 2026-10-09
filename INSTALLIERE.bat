@echo off
REM ================================================================
REM  INSTALLIERE.bat - Paket nach %ProgramData%\Autodesk\ApplicationPlugins
REM  (fuer alle Benutzer; Benutzer duerfen dort Ordner anlegen, keine Adminrechte noetig).
REM  Die PackageContents.xml muss DIREKT im Paketordner liegen.
REM
REM  Laeuft ein Max-Jahrgang, ist SEINE .dlu gesperrt. Dann wird nur
REM  dieser Jahrgang uebersprungen (und gemeldet) - alle anderen werden
REM  ersetzt. Frueher brach die ganze Installation ab.
REM ================================================================
setlocal enabledelayedexpansion
cd /d "%~dp0"
set "OUTPUT=%~dp0output"
set "DEST=%ProgramData%\Autodesk\ApplicationPlugins\JSImport"
set "ALT=%APPDATA%\Autodesk\ApplicationPlugins\JSImport"

if not exist "%OUTPUT%" (echo FEHLER: output\ fehlt - erst BUILD.bat. & goto ende)

mkdir "%DEST%\Contents\MacroScripts" >nul 2>&1
mkdir "%DEST%\Contents\Pre-Start-Up_Scripts" >nul 2>&1
mkdir "%DEST%\Contents\Post-Start-Up_Scripts" >nul 2>&1
set ZAHL=0
set GESPERRT=0
for /D %%V in ("%OUTPUT%\*") do (
  if exist "%%V\JSImport.dlu" (
    mkdir "%DEST%\Contents\%%~nxV" >nul 2>&1
    copy /Y "%%V\JSImport.dlu" "%DEST%\Contents\%%~nxV\" >nul 2>&1
    if errorlevel 1 (
      echo       Max %%~nxV laeuft gerade - diese Fassung NICHT ersetzt ^(Max schliessen, dann erneut^)
      set /a GESPERRT+=1
    ) else (
      set /a ZAHL+=1
    )
  )
)
copy /Y "%~dp0package\JSImport\PackageContents.xml" "%DEST%\" >nul
copy /Y "%~dp0scripts\JSImport.mcr" "%DEST%\Contents\MacroScripts\" >nul
copy /Y "%~dp0scripts\JSMenu_2025_2027.ms" "%DEST%\Contents\Pre-Start-Up_Scripts\" >nul
copy /Y "%~dp0scripts\JSMenu_2016_2024.ms" "%DEST%\Contents\Post-Start-Up_Scripts\" >nul
echo       %ZAHL% Max-Fassung(en) installiert, %GESPERRT% gesperrt, nach:
echo       %DEST%
echo.
echo In 3ds Max (neu starten): Menue "Jedi Survivor Tool" -^> "Import Jedi Survivor" / "Jedi Survivor Animations"
echo oder Datei -^> Importieren -^> eine .utoc bzw. JediSurvivor.exe des Spiels.
REM  alte Installation im Benutzerordner entfernen - sonst laedt Max das Paket zweimal
if exist "%ALT%" rmdir /s /q "%ALT%" >nul 2>&1
if exist "%ALT%" echo       ACHTUNG: alte Kopie in %ALT% ist gesperrt ^(Max laeuft^) - nach dem Schliessen erneut ausfuehren
:ende
if not "%JS_KEIN_PAUSE%"=="1" pause
