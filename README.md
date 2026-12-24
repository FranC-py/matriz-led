# Matriz LED

> **Compila sola en la nube.** Cada `git push` a `main` que toque `firmware/` o `app/` compila en
> GitHub Actions (pestaña *Actions*). Si subiste `VERSION_FIRMWARE` (firmware/src/main.cpp) o
> `VERSION_APP` (app/src/version.js), lo publica en *Releases* y la app lo ofrece en
> ⚙️ → "Buscar actualizaciones". No hace falta la compu. Ver `CLAUDE.md`.

Firmware para la XIAO ESP32-C6 + app de Android para manejarla por Bluetooth.
Basado en el esquema de VitaLink: la app baja el firmware de GitHub Releases y lo pasa por BLE.

## Firmware (`firmware/`, PlatformIO)

1. Abrí la carpeta `firmware` en VS Code con PlatformIO.
2. La primera vez subilo por USB (botón **Upload**). Tarda porque baja la plataforma del ESP32-C6.
3. Cada vez que compilás, `publicar_ota.py` sube `firmware.bin` a
   https://github.com/FranC-py/matriz-led/releases (si el repo no existe lo crea público).
4. Para que la app ofrezca actualizar: subí `VERSION_FIRMWARE` en `src/main.cpp` (1.0.0 -> 1.0.1) y compilá.

Ajustes en `src/main.cpp`:
- `ES_MATRIZ 0` = tira recta de 300 LEDs, `1` = matriz 15x20 en zigzag.
- `INVERTIR_X` / `INVERTIR_Y` si la matriz queda espejada o dada vuelta.
- Límite de corriente: se elige en la app (⚙️ Ajustes). Modelo medido en `mostrar()` de `src/main.cpp`.

Pines: datos D5 (GPIO23), potencia D6 (GPIO16), micrófono SCK D10, WS D9, SD D8.

## App (`app/`, Expo + react-native-ble-plx)

```
cd app
npm install
npx expo install --fix
npx expo run:android      (con el celular enchufado y depuración USB activada)
```

Para un APK que funcione sin la PC:
```
npx expo prebuild -p android
cd android
gradlew assembleRelease
```
El APK queda en `android/app/build/outputs/apk/release/app-release.apk`.

## Protocolo BLE

Servicio `6e5a0001-3c1f-4b8e-9d2a-7a1c0f4b2e10`
- `...0002` config (leer/escribir/notificar): `on=1;bri=80;modo=2;r=255;g=0;b=128;vel=5`
- `...0003` modos (leer): `Color|c;Respirar|cv;...` (c=color, v=velocidad, m=micrófono)
- `...0004` versión, `...0005` control OTA (OPEN:tamaño / DONE / ABORT), `...0006` datos OTA
