@echo off

chcp 65001 >nul
cd /d "%~dp0firmware"
echo Compilando y subiendo el firmware por USB... (la primera vez tarda varios minutos)
"%USERPROFILE%\.platformio\penv\Scripts\pio.exe" run -t upload > "%~dp0log_firmware.txt" 2>&1
echo FIN codigo %ERRORLEVEL% >> "%~dp0log_firmware.txt"
type "%~dp0log_firmware.txt"
timeout /t 60

