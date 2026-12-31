// Simulador de la matriz para la app: el MISMO motor del firmware (panel.cpp) compilado a WebAssembly.
// La app le manda la misma configuración que a la matriz ("k=v;k=v", proyectos, dibujos) y dibuja
// lo que sale, así se ve la mini matriz aunque no esté conectada.
#include "Arduino.h"
#include "panel.h"

unsigned long simMs = 0;
#define EXPORTAR(n) extern "C" __attribute__((export_name(n)))

// ---- Estado del modo "Básico" (copia del de main.cpp) ----
#define ES_MATRIZ 1
#define COLS 15
#define FILAS 20
#define NUM_LEDS 300
enum { M_COLOR, M_RESPIRAR, M_ARCOIRIS, M_VUMETRO, M_PULSO, M_FUEGO, M_LLUVIA, M_CHISPAS, M_ONDAS, CANT_MODOS };
struct { uint8_t on = 1, brillo = 150, modo = M_ARCOIRIS, r = 255, g = 45, b = 149, vel = 5; } estado;
static uint8_t px[NUM_LEDS][3];
static bool golpe = false; static float nivelMic = 0; static float bandasMic[16];
static int idx(int x, int y) { return y * COLS + x; }   // y = 0 abajo
static void ponerPx(int x, int y, uint8_t r, uint8_t g, uint8_t b) { if (x < 0 || x >= COLS || y < 0 || y >= FILAS) return; uint8_t* p = px[idx(x, y)]; p[0] = r; p[1] = g; p[2] = b; }
static void sumarPx(int x, int y, uint8_t r, uint8_t g, uint8_t b) { if (x < 0 || x >= COLS || y < 0 || y >= FILAS) return; uint8_t* p = px[idx(x, y)]; p[0] = min(255, p[0] + r); p[1] = min(255, p[1] + g); p[2] = min(255, p[2] + b); }
static void limpiar() { memset(px, 0, sizeof(px)); }
static void desvanecer(uint8_t cuanto) { for (int i = 0; i < NUM_LEDS; i++) for (int c = 0; c < 3; c++) px[i][c] = (px[i][c] * (255 - cuanto)) >> 8; }
struct Adafruit_NeoPixel {
  static uint32_t ColorHSV(uint16_t hue, uint8_t sat, uint8_t val) {
    uint8_t r, g, b; uint32_t h = (hue * 1530L + 32768) / 65536;
    if (h < 510) { b = 0; if (h < 255) { r = 255; g = h; } else { r = 510 - h; g = 255; } }
    else if (h < 1020) { r = 0; if (h < 765) { g = 255; b = h - 510; } else { g = 1020 - h; b = 255; } }
    else if (h < 1530) { g = 0; if (h < 1275) { r = h - 1020; b = 255; } else { r = 255; b = 1530 - h; } }
    else { r = 255; g = b = 0; }
    uint32_t v1 = 1 + val; uint16_t s1 = 1 + sat; uint8_t s2 = 255 - sat;
    return ((((((r * s1) >> 8) + s2) * v1) & 0xff00) << 8) | (((((g * s1) >> 8) + s2) * v1) & 0xff00) | (((((b * s1) >> 8) + s2) * v1) >> 8);
  }
};
static void hsv(uint16_t h, uint8_t s, uint8_t v, uint8_t& r, uint8_t& g, uint8_t& b) { uint32_t c = Adafruit_NeoPixel::ColorHSV(h, s, v); r = c >> 16; g = c >> 8; b = c; }
#include "efectos.inc"   // efColor(), efArcoiris(), ... sacados de main.cpp por construir.sh

// ---- Entrada / salida ----
static uint8_t entrada[4096];
static uint8_t salida[PANEL_W * PANEL_H * 3];   // RGB, fila 0 = arriba, ya con el brillo de la música
static char estadoTxt[128];
static bool reiniciar = true;
static unsigned long ultimoTick = 0;

EXPORTAR("sim_entrada") uint8_t* sim_entrada() { return entrada; }
EXPORTAR("sim_salida") uint8_t* sim_salida() { return salida; }
EXPORTAR("sim_estado") const char* sim_estado() { panelEstado(estadoTxt, sizeof(estadoTxt)); return estadoTxt; }
EXPORTAR("sim_iniciar") void sim_iniciar(uint32_t semilla) {
  srand(semilla); panelCargarRecords();
  escena = { ESC_ANIM, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0 };
}

// Misma configuración que la matriz ("k=v;k=v", n bytes en la entrada)
EXPORTAR("sim_config") void sim_config(int n) {
  static char copia[4096]; if (n >= (int)sizeof(copia)) n = sizeof(copia) - 1;
  memcpy(copia, entrada, n); copia[n] = 0;
  for (char* par = strtok(copia, ";"); par; par = strtok(NULL, ";")) {
    char* igual = strchr(par, '='); if (!igual) continue; *igual = 0;
    const char* val = igual + 1; int v = atoi(val);
    if      (!strcmp(par, "on"))   estado.on = v != 0;
    else if (!strcmp(par, "bri"))  estado.brillo = constrain(v, 0, 255);
    else if (!strcmp(par, "modo")) estado.modo = constrain(v, 0, CANT_MODOS - 1);
    else if (!strcmp(par, "r"))    estado.r = constrain(v, 0, 255);
    else if (!strcmp(par, "g"))    estado.g = constrain(v, 0, 255);
    else if (!strcmp(par, "b"))    estado.b = constrain(v, 0, 255);
    else if (!strcmp(par, "vel"))  estado.vel = constrain(v, 1, 10);
    else if (!strcmp(par, "esc"))  { escena.tipo = constrain(v, 0, 7); reiniciar = true; }
    else if (!strcmp(par, "fi"))   { escena.fiesta = constrain(v, 0, 31); reiniciar = true; }
    else if (!strcmp(par, "an"))   { escena.anim = constrain(v, 0, 63); reiniciar = true; }
    else if (!strcmp(par, "jg"))   { escena.juego = constrain(v, 0, 31); reiniciar = true; }
    else if (!strcmp(par, "pal"))  { escena.paleta = constrain(v, 0, 8); if (escena.tipo != ESC_JUEGO) reiniciar = true; }
    else if (!strcmp(par, "mus"))  escena.musica = v ? 1 : 0;
    else if (!strcmp(par, "tc"))   { escena.txtCol = constrain(v, 0, 3); if (escena.tipo == ESC_MENSAJE) reiniciar = true; }
    else if (!strcmp(par, "tf"))   { escena.txtFondo = constrain(v, 0, 5); if (escena.tipo == ESC_MENSAJE) reiniciar = true; }
    else if (!strcmp(par, "rot"))  { long sg = constrain(atol(val), 0L, 36000L); rotacionMs = sg * 1000UL; escena.rotSeg = sg ? 1 : 0; }
    else if (!strcmp(par, "tm"))   { escena.txtModo = constrain(v, 0, 2); if (escena.tipo == ESC_MENSAJE) reiniciar = true; }
    else if (!strcmp(par, "rm"))   { escena.relojModo = v ? 1 : 0; if (escena.tipo == ESC_RELOJ) reiniciar = true; }
    else if (!strcmp(par, "hora")) panelHora((uint32_t)strtoul(val, NULL, 10));
    else if (!strcmp(par, "cd"))   { cuentaObjetivo = (uint32_t)strtoul(val, NULL, 10); if (escena.tipo == ESC_RELOJ) reiniciar = true; }
    else if (!strcmp(par, "ctx"))  { strncpy(textoCuenta, val, sizeof(textoCuenta) - 1); textoCuenta[sizeof(textoCuenta) - 1] = 0; if (escena.tipo == ESC_RELOJ) reiniciar = true; }
    else if (!strcmp(par, "pl"))   { panelListaPropia(val); if (escena.tipo == ESC_FIESTA && escena.fiesta == FIESTA_PROPIA) reiniciar = true; }
    else if (!strcmp(par, "pjp"))  panelProyectoIr((uint32_t)strtoul(val, NULL, 10));
    else if (!strcmp(par, "pjz"))  panelProyectoPausa(v != 0);
    else if (panelAnioNuevoParam(par, val)) {}
    else if (!strcmp(par, "txt"))  { strncpy(textoPanel, val, sizeof(textoPanel) - 1); textoPanel[sizeof(textoPanel) - 1] = 0; if (escena.tipo == ESC_MENSAJE) reiniciar = true; }
  }
}
// Dibujos y proyectos del editor: los mismos paquetes que van por Bluetooth ('F','P','C','J','K')
EXPORTAR("sim_paquete") void sim_paquete(int n) { panelDibujo(entrada, n); }
EXPORTAR("sim_boton") void sim_boton(int c) { panelBoton((char)c); }

// Avanza hasta "ms" y deja el cuadro en la salida. Devuelve 0 si está apagada.
EXPORTAR("sim_tick") int sim_tick(uint32_t ms) {
  uint32_t dt = ms - simMs; if (dt > 200) dt = 200;
  simMs = ms;
  // "Música" de mentira (120 bpm) para que se vean las animaciones que escuchan
  static uint32_t proxGolpe = 0; golpe = false;
  if (ms >= proxGolpe) { golpe = true; proxGolpe = ms + 500; }
  float fase = (ms % 500) / 500.0f; nivelMic = 0.9f * (1 - fase);
  for (int i = 0; i < 16; i++) bandasMic[i] = fmaxf(0, (1 - fase) * (0.9f - i * 0.04f) + 0.25f * sinf(ms * 0.004f + i));
  // Año Nuevo: igual que la matriz (los últimos 30 s se ven aunque esté apagada)
  bool anio = panelAnioNuevoToma() || (estado.on && estado.brillo && escena.tipo == ESC_BASICO && panelAnioNuevoAviso());
  if (!anio && (!estado.on || !estado.brillo)) { memset(salida, 0, sizeof(salida)); return 0; }
  if (escena.tipo != ESC_BASICO || anio) {
    if (reiniciar) { reiniciar = false; panelArrancar(); }
    float v = estado.vel <= 5 ? 0.3f + (estado.vel - 1) * 0.175f : 1.0f + (estado.vel - 5) * 0.3f;
    panelTick(ms, golpe, true, bandasMic, v, estado.r, estado.g, estado.b);
    float fm = panelFactorMusica();
    for (int y = 0; y < PANEL_H; y++) for (int x = 0; x < PANEL_W; x++) {
      uint8_t r, g, b; panelPixel(x, y, r, g, b);
      uint8_t* o = salida + (y * PANEL_W + x) * 3;
      o[0] = min(255.f, r * fm); o[1] = min(255.f, g * fm); o[2] = min(255.f, b * fm);
    }
    return 1;
  }
  reiniciar = true;
  t += dt / 1000.0f * (estado.vel / 5.0f);
  switch (estado.modo) {
    case M_COLOR: efColor(); break; case M_RESPIRAR: efRespirar(); break; case M_ARCOIRIS: efArcoiris(); break;
    case M_VUMETRO: efVumetro(); break; case M_PULSO: efPulso(); break; case M_FUEGO: efFuego(); break;
    case M_LLUVIA: efLluvia(); break; case M_CHISPAS: efChispas(); break; default: efOndas(); break;
  }
  for (int y = 0; y < FILAS; y++) for (int x = 0; x < COLS; x++) {
    const uint8_t* p = px[idx(x, FILAS - 1 - y)]; uint8_t* o = salida + (y * COLS + x) * 3;
    o[0] = p[0]; o[1] = p[1]; o[2] = p[2];
  }
  return 1;
}
