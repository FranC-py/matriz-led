#!/usr/bin/env bash
# Compila el simulador (motor del panel -> WebAssembly) y lo deja para la app en app/src/simulador/motor.js
# Necesita wasi-sdk (https://github.com/WebAssembly/wasi-sdk): WASI_SDK=/ruta/a/wasi-sdk bash firmware/sim/construir.sh
set -e
cd "$(dirname "$0")"
: "${WASI_SDK:?Falta WASI_SDK (carpeta de wasi-sdk)}"
# Los efectos del modo Básico se sacan de main.cpp (así quedan iguales a los de la matriz)
python3 - <<'PY'
s = open('../src/main.cpp', encoding='utf-8').read()
a = s.index('static float t = 0;')
b = s.index('// ======================================================================\n// Programa')
open('efectos.inc', 'w', encoding='utf-8').write('// Generado por construir.sh desde src/main.cpp\n' + s[a:b])
PY
"$WASI_SDK/bin/clang++" --target=wasm32-wasip1 --sysroot="$WASI_SDK/share/wasi-sysroot" -O2 -std=gnu++17 \
  -fno-exceptions -mexec-model=reactor -Wno-misleading-indentation -I. -I../include \
  ../src/panel.cpp sim.cpp -o sim.wasm -Wl,--strip-all
mkdir -p ../../app/src/simulador
python3 - <<'PY'
import base64
b = open('sim.wasm', 'rb').read()
open('../../app/src/simulador/motor.js', 'w').write(
  '// Generado por firmware/sim/construir.sh: motor del panel en WebAssembly (base64). No editar a mano.\n'
  f'export default "{base64.b64encode(b).decode()}";\n')
print(f'sim.wasm: {len(b)} bytes')
PY
