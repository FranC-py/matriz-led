@echo off
chcp 65001 >nul
set PEN=%USERPROFILE%\.platformio\penv\Scripts
echo Instalando las dependencias de Python que pide la plataforma del ESP32-C6 (pioarduino)...
"%PEN%\uv.exe" pip install --python "%PEN%\python.exe" "pioarduino>=6.2.0" "littlefs-python>=0.16.0" "fatfs-ng>=0.1.14" "pyyaml>=6.0.2" "rich-click>=1.8.6" "zopfli>=0.2.2" "intelhex>=2.3.0" "rich>=14.0.0" "cryptography>=46.0.7,<47.0.0" "certifi>=2025.8.3" "ecdsa>=0.19.1" "bitstring>=4.3.1" "reedsolo>=1.5.3,<1.8" "esp-idf-size>=2.3.1" "esp-coredump>=1.17.1" "pyelftools>=0.32"
echo Codigo %ERRORLEVEL%
"%PEN%\pio.exe" --version
