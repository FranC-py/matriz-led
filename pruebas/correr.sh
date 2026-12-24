#!/usr/bin/env bash
# Pruebas en la compu/nube (sin placa): compilan el código del firmware con "stubs" de Arduino.
#   bash pruebas/correr.sh          -> todas (≈2-5 min)
#   bash pruebas/correr.sh rapido   -> solo compilar y lo más corto
set -e
cd "$(dirname "$0")"; F=../firmware; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
FL="-std=gnu++17 -Wno-misleading-indentation"
echo "== 1. main.cpp compila (sintaxis; servidor_ble e invitados se prueban solo en GitHub Actions)"
g++ $FL -fsyntax-only -DPIN_LED=15 -Imain -I$F/include $F/src/main.cpp
echo "== 2. Motor del panel: todas las escenas + editor, con AddressSanitizer"
g++ $FL -O1 -g -fsanitize=address,undefined -Ipanel -I$F/include $F/src/panel.cpp panel/test3.cpp -o $T/t3
(cd $T && ./t3 | tail -4)
if [ "$1" != "rapido" ]; then
  g++ $FL -O1 -fsanitize=address -Ipanel -I$F/include $F/src/panel.cpp panel/test2.cpp -o $T/t2 && $T/t2 | tail -1
fi
echo "== 3. OTA comprimida (descompresor + tarea de escritura)"
python3 -c "
import zlib,os
d=open('$F/src/panel.cpp','rb').read()*25+os.urandom(30000)
open('$T/raw.bin','wb').write(d); c=zlib.compressobj(9,zlib.DEFLATED,-15); open('$T/fw.z','wb').write(c.compress(d)+c.flush())"
g++ $FL -O1 -g -fsanitize=address -Iota -I$F/include -I$F/src $F/src/ota.cpp ota/t.cpp -o $T/ota -lpthread && $T/ota $T/raw.bin $T/fw.z
echo "   (esperado: modo 0 y 1 fin=1 igual=1; modo 2 fin=0 porque está cortado a propósito)"
if [ "$1" != "rapido" ]; then
  echo "== 4. Juegos: ¿siempre hay salida? (bot que busca, 40 partidas) y partidas largas"
  g++ $FL -O2 -Ijuegos -I$F/include juegos/h.cpp -o $T/h && $T/h
  g++ $FL -O1 -fsanitize=address -Ijuegos -I$F/include juegos/largo.cpp -o $T/l && $T/l
fi
echo "== OK"
