@echo off
if not "%MLOG%"=="1" (
  set MLOG=1
  powershell -NoProfile -Command "cmd /c %~f0 %* 2>&1 | Tee-Object -FilePath %~dp0log_app.txt; exit $LASTEXITCODE"
  if errorlevel 1 exit /b 1
  exit /b 0
)
chcp 65001 >nul
cd /d "%~dp0app"
set PY="%USERPROFILE%\.platformio\penv\Scripts\python.exe"
echo === Version ===
%PY% publicar_app.py sync || goto :error
echo === Dependencias ===
call npm install || goto :error
echo === Prebuild ===
if not exist android\gradlew.bat call npx expo prebuild -p android || goto :error
%PY% publicar_app.py sync
echo === Compilando APK (Gradle) ===
cd /d "%~dp0app\android"
echo Carpeta: %CD%
call "%~dp0app\android\gradlew.bat" assembleRelease || goto :error
copy /y "app\build\outputs\apk\release\app-release.apk" "%~dp0MatrizLED.apk"
cd /d "%~dp0app"
echo === Publicando en GitHub ===
%PY% publicar_app.py publicar || goto :error
if "%~1"=="instalar" call "%~dp0instalar_app.bat"
echo.
echo LISTO
exit /b 0
:error
echo.
echo *** FALLO, revisa los mensajes de arriba ***
exit /b 1
