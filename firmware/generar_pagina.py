"""Arma firmware/include/pagina_juego.h desde web/juego.html (+ web/juegos.json), comprimida con gzip.
Correr después de tocar la página:  python3 firmware/generar_pagina.py"""
import gzip, os
AQUI = os.path.dirname(os.path.abspath(__file__))
WEB = os.path.join(AQUI, "..", "web")
html = open(os.path.join(WEB, "juego.html"), encoding="utf-8").read()
juegos = open(os.path.join(WEB, "juegos.json"), encoding="utf-8").read().strip()
assert "__JUEGOS__" in html
datos = gzip.compress(html.replace("__JUEGOS__", juegos).encode("utf-8"), 9, mtime=0)
filas = [", ".join(str(b) for b in datos[i:i + 24]) for i in range(0, len(datos), 24)]
salida = ("// Generado desde web/juego.html (comprimida con gzip: carga mucho más rápido)\n#pragma once\n#include <Arduino.h>\n"
          "static const uint8_t PAGINA_JUEGO_GZ[] PROGMEM = {\n  " + ",\n  ".join(filas) + "\n};\n"
          f"static const size_t PAGINA_JUEGO_LARGO = {len(datos)};\n")
open(os.path.join(AQUI, "include", "pagina_juego.h"), "w", encoding="utf-8").write(salida)
print(f"pagina_juego.h: {len(html)} -> {len(datos)} bytes")
