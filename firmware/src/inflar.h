// Descompresor "deflate" (el de zip/gzip) en modo streaming: lee de leerByte() y escribe con emitir().
// Basado en el algoritmo de "puff" (zlib). Ventana de 32 KB que también hace de buffer de salida.
#pragma once
#include <stdint.h>
#include <string.h>

struct Inflador {
  // Lo que hay que darle: de dónde sale cada byte comprimido (-1 = cortar) y a dónde va la salida (bloques de 4 KB)
  int (*leerByte)(void* ctx); bool (*escribir)(void* ctx, const uint8_t* d, size_t n); void* ctx;
  uint8_t ventana[32768]; uint32_t wpos = 0, flushed = 0;
  uint32_t bitbuf = 0; int bitcnt = 0; bool error = false;
  struct Arbol { uint16_t cuenta[16]; uint16_t sim[288]; } tl, td;

  int bits(int n) {
    while (bitcnt < n) { int b = leerByte(ctx); if (b < 0) { error = true; return 0; } bitbuf |= (uint32_t)b << bitcnt; bitcnt += 8; }
    int v = bitbuf & ((1u << n) - 1); bitbuf >>= n; bitcnt -= n; return v;
  }
  bool vaciar(bool todo) {
    while (wpos - flushed >= 4096 || (todo && wpos > flushed)) {
      uint32_t n = wpos - flushed; if (n > 4096) n = 4096;
      uint32_t o = flushed & 32767; if (o + n > 32768) n = 32768 - o;
      if (!escribir(ctx, ventana + o, n)) { error = true; return false; }
      flushed += n;
    }
    return true;
  }
  inline void emitir(uint8_t b) { ventana[wpos & 32767] = b; wpos++; if (wpos - flushed >= 4096) vaciar(false); }
  static int construir(Arbol* t, const uint8_t* largos, int n) {
    memset(t->cuenta, 0, sizeof(t->cuenta));
    for (int i = 0; i < n; i++) t->cuenta[largos[i]]++;
    if (t->cuenta[0] == n) return 0;
    int izq = 1; for (int l = 1; l < 16; l++) { izq <<= 1; izq -= t->cuenta[l]; if (izq < 0) return -1; }
    uint16_t offs[16]; offs[1] = 0; for (int l = 1; l < 15; l++) offs[l + 1] = offs[l] + t->cuenta[l];
    for (int i = 0; i < n; i++) if (largos[i]) t->sim[offs[largos[i]]++] = i;
    return izq;
  }
  int decodificar(Arbol* t) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
      code |= bits(1); if (error) return -1;
      int count = t->cuenta[len];
      if (code - count < first) return t->sim[index + (code - first)];
      index += count; first += count; first <<= 1; code <<= 1;
    }
    error = true; return -1;
  }
  bool codigos() {
    static const uint16_t LBASE[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const uint8_t LEXT[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const uint16_t DBASE[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const uint8_t DEXT[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    for (;;) {
      int s = decodificar(&tl); if (error || s < 0) return false;
      if (s < 256) { emitir(s); if (error) return false; continue; }
      if (s == 256) return true;
      s -= 257; if (s >= 29) { error = true; return false; }
      int len = LBASE[s] + bits(LEXT[s]);
      int ds = decodificar(&td); if (error || ds < 0 || ds >= 30) { error = true; return false; }
      uint32_t dist = DBASE[ds] + bits(DEXT[ds]); if (error) return false;
      if (dist > wpos || dist > 32768) { error = true; return false; }
      uint32_t src = wpos - dist;
      while (len--) { emitir(ventana[src & 32767]); src++; }
      if (error) return false;
    }
  }
  bool bloqueGuardado() {
    bitbuf = 0; bitcnt = 0;
    int a = leerByte(ctx), b = leerByte(ctx), c = leerByte(ctx), d = leerByte(ctx);
    if (a < 0 || b < 0 || c < 0 || d < 0) { error = true; return false; }
    unsigned len = a | (b << 8); if ((len ^ 0xFFFF) != (unsigned)(c | (d << 8))) { error = true; return false; }
    while (len--) { int x = leerByte(ctx); if (x < 0) { error = true; return false; } emitir(x); if (error) return false; }
    return true;
  }
  bool fijo() {
    uint8_t l[288]; int i = 0;
    for (; i < 144; i++) l[i] = 8; for (; i < 256; i++) l[i] = 9; for (; i < 280; i++) l[i] = 7; for (; i < 288; i++) l[i] = 8;
    construir(&tl, l, 288); for (i = 0; i < 30; i++) l[i] = 5; construir(&td, l, 30);
    return codigos();
  }
  bool dinamico() {
    static const uint8_t ORDEN[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4; if (error || nlen > 286 || ndist > 30) { error = true; return false; }
    uint8_t l[320]; memset(l, 0, sizeof(l));
    for (int i = 0; i < ncode; i++) l[ORDEN[i]] = bits(3);
    if (error || construir(&tl, l, 19) != 0) { error = true; return false; }
    int i = 0;
    while (i < nlen + ndist) {
      int s = decodificar(&tl); if (error || s < 0) return false;
      if (s < 16) { l[i++] = s; continue; }
      int v = 0, rep;
      if (s == 16) { if (!i) { error = true; return false; } v = l[i - 1]; rep = 3 + bits(2); }
      else if (s == 17) rep = 3 + bits(3); else rep = 11 + bits(7);
      if (error || i + rep > nlen + ndist) { error = true; return false; }
      while (rep--) l[i++] = v;
    }
    if (!l[256]) { error = true; return false; }
    int e = construir(&tl, l, nlen); if (e < 0 || (e > 0 && nlen - tl.cuenta[0] != 1)) { error = true; return false; }
    e = construir(&td, l + nlen, ndist); if (e < 0 || (e > 0 && ndist - td.cuenta[0] != 1)) { error = true; return false; }
    return codigos();
  }
  // Descomprime todo el flujo. true = terminó bien (y vació la salida)
  bool correr() {
    wpos = flushed = 0; bitbuf = 0; bitcnt = 0; error = false;
    int ultimo = 0;
    do {
      ultimo = bits(1); int tipo = bits(2); if (error) return false;
      bool ok = tipo == 0 ? bloqueGuardado() : tipo == 1 ? fijo() : tipo == 2 ? dinamico() : (error = true, false);
      if (!ok || error) return false;
    } while (!ultimo);
    return vaciar(true);
  }
};
