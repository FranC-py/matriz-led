# Matriz LED — notas para Claude

Proyecto de Franco (técnico electrónico): matriz LED que se lleva en el pecho (arnés GoPro) para el viaje de
egresados a Bariloche (salida 25/12/2026). **Hablale siempre en español rioplatense**, directo y sin vueltas.
La compu de él queda APAGADA durante el viaje: todo se hace desde acá y se compila en GitHub Actions.

## Cómo se trabaja sin la compu (lo más importante)

1. Editás el código en este repo y hacés `git push` a `main` (la app de Claude en GitHub tiene permiso desde el 25/12/2026).
2. GitHub Actions compila solo (`.github/workflows/firmware.yml` y `app.yml`). Mirá el resultado con
   `gh run list -R FranC-py/matriz-led` / `gh run view <id> --log-failed`.
3. **Solo se publica si subiste la versión**:
   - Firmware: `VERSION_FIRMWARE` en `firmware/src/main.cpp` (+ `firmware/NOTAS.md` = lo que ve en la app).
   - App: `VERSION_APP` en `app/src/version.js` (+ `app/NOTAS.md`). `publicar_app.py sync` pone versionCode solo.
   Si la versión ya existe, compila (sirve de prueba) pero NO pisa la release. Para pisarla: correr el
   workflow a mano con "pisar" (`gh workflow run firmware.yml -f pisar=true`).
4. Él instala desde la app: ⚙️ → "Buscar actualizaciones" (necesita un rato de internet; primero la app,
   después la placa). La placa se actualiza por Bluetooth sin internet.
5. Antes de pushear corré `bash pruebas/correr.sh` (o `rapido`): compila con stubs y prueba el motor del panel,
   el editor, la OTA comprimida y que los juegos siempre tengan salida. No hay placa ni celular conectados.

La app busca releases en este repo (público): tags `vX.Y.Z` (firmware.bin + firmware.z) y `app-vX.Y.Z` (MatrizLED.apk).
El APK se firma con `app/android/app/debug.keystore` (tiene que ser ese, si no Android no deja actualizar).

## Hardware

- Matriz 15×20 = 300 WS2812B en zigzag por columnas. LED 0 abajo a la izquierda, el último arriba a la derecha.
- Seeed **XIAO ESP32-C6**. DATA = D5 (GPIO23) → 74ACT245. Enable de potencia = D6 (GPIO16) → 2N7000 → IRF4905.
- Micrófono INMP441: SCK = D10 (GPIO18), WS = D9 (GPIO20), SD = D8 (GPIO19), VDD 3V3, L/R a GND.
  (24/12 el micrófono daba todo en 0: probablemente cableado/soldadura, el código no cambió. Él lo iba a medir.)
- Power bank UGREEN PB312. **No usar pines de UART0.**
- Corriente medida (fuente de laboratorio, 4,9–5 V): base 150 mA + 0,041 mA por unidad de color (0–255) de cada canal,
  pero a mucha corriente consume menos (caída de tensión): real = lineal − 0,00011·lineal² (mA). Satura ≈2,4 A.
  Pruebas con el limitador viejo: límite 2 A → 1,64 A reales; 3 A → ~2,07 A. El modelo está en `mostrar()` de main.cpp.
  Si él manda medidas nuevas, recalculá `MA_POR_UNIDAD` y `MA_CURVA`.

## Firmware (`firmware/`, PlatformIO, pioarduino 55.03.313 / Arduino core 3.3 / IDF 5.5)

- `src/main.cpp`: estado, protocolo de config, micrófono, modos básicos, `mostrar()` (brillo + limitador), calibración, loop.
- `src/panel.cpp`: motor de escenas (fiestas, mensajes, 35 animaciones, 10 juegos, dibujo, reloj, **editor/proyecto**).
  Tablas rápidas de sin/dist/ángulo; interpola entre pasos para ~60 fps.
- `src/servidor_ble.cpp`: BLE (NimBLE). Servicio `6e5a0001-3c1f-4b8e-9d2a-7a1c0f4b2e10`; 0002 config, 0004 versión,
  0007 telemetría, 0008 diag mic, 0009 botones, 000a dibujo (también partes del proyecto 'J'/'K'), 000b pantalla en vivo.
- `src/ota.cpp` + `src/inflar.h`: OTA por BLE. `OPEN:tam` normal u `OPENZ:comprimido:final` (deflate, la placa descomprime al vuelo).
- `src/invitados.cpp`: AP WiFi "MatrizLED-Juegos" (clave en el QR), IP 4.3.2.1 (pública a propósito: Android ignora
  portales cautivos con IP privada), página `web/juego.html` comprimida en `include/pagina_juego.h`
  (después de tocar la página: `python3 firmware/generar_pagina.py`; los juegos están en `web/juegos.json`), fila y turnos.
- Config por BLE: texto `k=v;k=v`. Claves: on, bri, modo, r,g,b, vel, esc (0 básico,1 fiesta,2 mensaje,3 anim,4 juego,
  5 dibujo,6 reloj,7 proyecto), fi, an, jg, pal, mus, tc, tf, rot (segundos, hasta 36000), tm, rm, cd, ctx, txt, pl,
  inv, tt, ps, pv, pjp (ir a ms), pjz (pausa), cal (patrón de calibración 1–12), lmt (límite mA, 0 = sin límite).

## App (`app/`, Expo 57 / RN 0.86, react-native-ble-plx, solo Android, carpeta android/ incluida)

- `App.js` (pantalla principal), `src/Editor.js` (editor tipo video con línea de tiempo), `src/Pantalla.js` (vista en vivo),
  `src/ble.js`, `src/Calibracion.js`, `modules/notificacion-matriz` (notificación con botones, Kotlin).
- Formato binario del proyecto del editor: ver `serializar()` en Editor.js y `pjParsear()` en panel.cpp (tienen que coincidir).
- Rendimiento: el celu es un Samsung A14 (lento). No redibujar toda la app con la telemetría (va filtrada por clave).

## Simulador (la mini matriz sin conexión)

- `firmware/sim/sim.cpp` envuelve `panel.cpp` (el MISMO motor) + los efectos del modo Básico (sacados de main.cpp)
  y se compila a WebAssembly con wasi-sdk: `WASI_SDK=... bash firmware/sim/construir.sh` -> `app/src/simulador/motor.js`.
  GitHub Actions lo recompila solo en cada build de la app.
- `app/src/simulador/Simulador.js` lo corre en un WebView (react-native-webview) y dibuja la matriz.
  `app/src/espejo.js` guarda todo lo que se le manda a la matriz (config, dibujos, proyectos): el simulador
  arranca con eso, y lo que se cambia sin conexión se manda solo al conectar.
- `app/src/fiestasDef.js`: copia de las fiestas de panel.cpp para abrirlas en el Editor ("Editar fiesta").
  Si cambiás una fiesta en panel.cpp, cambiala también ahí.

## Cosas que él pidió y hay que respetar

- No comprar nada sin confirmación. No escribir sus contraseñas.
- Si en algún momento volvés a tener su compu: no cerrar VS Code ni tocar la ventana del video de la segunda pantalla.
