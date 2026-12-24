@echo off
set ADB=%LOCALAPPDATA%\Android\Sdk\platform-tools\adb.exe
if defined ANDROID_HOME set ADB=%ANDROID_HOME%\platform-tools\adb.exe
echo Usando %ADB%
"%ADB%" devices
"%ADB%" install -r "%~dp0MatrizLED.apk"
