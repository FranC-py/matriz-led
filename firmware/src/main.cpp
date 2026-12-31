// Matriz LED - XIAO ESP32-C6
// Control por Bluetooth desde la app "Matriz LED" + actualización OTA por Bluetooth.
// Para que la app vea una actualización: subí VERSION_FIRMWARE y compilá (se publica sola).

#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <ESP_I2S.h>
#include <algorithm>
#include <Preferences.h>
#include <math.h>
#include "estado.h"
#include "servidor_ble.h"
#include "ota.h"
#include "panel.h"
#include "invitados.h"

const char* VERSION_FIRMWARE = "1.11.0";

// ---------------- Hardware ----------------
#define PIN_DATOS   23    // D5 -> 74ACT245 -> DIN
#define PIN_MATRIZ  16    // D6 -> 2N7000 -> IRF4905 (HIGH = tira con alimentación)
#define PIN_LED     15    // LED de la XIAO (se prende con LOW)
#define MIC_SCK     18    // D10
#define MIC_WS      20    // D9
#define MIC_SD      19    // D8

// ---------------- Forma de la tira ----------------
// 0 = tira recta de 300 LEDs (prueba)   1 = matriz 15x20 con tiras verticales en zigzag
#define ES_MATRIZ   1   // 15 columnas x 20 filas, zigzag vertical: LED 0 abajo a la izquierda, el último arriba a la derecha
#if ES_MATRIZ
  #define COLS  15
  #define FILAS 20
#else
  #define COLS  1
  #define FILAS 300
#endif
#define NUM_LEDS (COLS * FILAS)
#define INVERTIR_X 0      // si la matriz queda espejada de costado, poné 1
#define INVERTIR_Y 0      // si queda dada vuelta, poné 1

// Corriente: modelo medido con fuente de laboratorio (24/12/2026, 12 patrones, 4,9-5 V):
//   I = 150 mA (base: XIAO + 300 chips en negro) + 0,041 mA por cada unidad de color (0-255) de cada canal
//   -> un LED blanco al 100% ~31 mA; toda la matriz blanca al 100% ~9,5 A. Error de las medidas < 5%.
//   A corriente alta consume MENOS que eso (caída de tensión en cables y placa). Con las pruebas del
//   limitador (2 A -> 1,64 A reales; 3 A -> 2,07 A) la corriente real de los LEDs queda:
//   real = lineal - 0,00011 * lineal^2  (en mA). Se satura cerca de 2,4 A en total con este cableado.
#define MA_BASE      150.0f
#define MA_POR_UNIDAD 0.041f
#define MA_CURVA     0.00011f
static float maReal(float lineal) { lineal = min(lineal, 0.5f / MA_CURVA); return lineal - MA_CURVA * lineal * lineal; }
static float maLinealPara(float real) {   // inversa: cuánto "lineal" da esa corriente real
  float d = 1 - 4 * MA_CURVA * real;
  return d <= 0 ? 0.5f / MA_CURVA : (1 - sqrtf(d)) / (2 * MA_CURVA);
}
static uint16_t limiteMa = 2000;   // máximo total (mA) que se permite; 0 = sin límite. Se elige en la app
static uint8_t brilloForzado = 0;  // Año Nuevo con la matriz apagada: se prende sola con este brillo

// ---------------- Modos ----------------
// nombre|usa  (c = color, v = velocidad, m = micrófono). Sin tildes: viajan por BLE.
const char* LISTA_MODOS =
  "Color|c;Respirar|cv;Arcoiris|v;Vumetro|cm;Pulso|cm;Fuego|v;Lluvia|cv;Chispas|cv;Ondas|m";
enum { M_COLOR, M_RESPIRAR, M_ARCOIRIS, M_VUMETRO, M_PULSO, M_FUEGO, M_LLUVIA, M_CHISPAS, M_ONDAS, CANT_MODOS };

Estado estado = { true, 80, M_ARCOIRIS, 255, 0, 120, 5, 0, 30, 5 };
static uint8_t modoActivo = M_ARCOIRIS;        // el que se ve (en automático va cambiando)
static unsigned long apagarEn = 0;             // apagado programado (millis), 0 = sin timer
static uint8_t antena = 0;                     // 0 = antena interna, 1 = externa (conector U.FL)
static unsigned long diagHasta = 0;             // hasta cuándo mandar el diagnóstico del micrófono
// ---- Calibración de corriente: patrones fijos con valores exactos (sin el brillo de la app) ----
// Peor caso de datasheet: 20 mA por color a 255 (60 mA un LED blanco). Ninguno pasa de ~1,2 A.
struct PatronCal { uint16_t n; uint8_t r, g, b; };
static const PatronCal PATRONES_CAL[] = {
  { 0, 0, 0, 0 },            // 1  todo negro: consumo base
  { 10, 255, 0, 0 },         // 2  10 rojos al 100%
  { 10, 0, 255, 0 },         // 3  10 verdes al 100%
  { 10, 0, 0, 255 },         // 4  10 azules al 100%
  { 10, 255, 255, 255 },     // 5  10 blancos al 100%
  { 20, 255, 255, 255 },     // 6  20 blancos al 100%
  { 20, 128, 128, 128 },     // 7  20 blancos al 50%
  { 300, 8, 8, 8 },          // 8  300 blancos al 3%
  { 300, 15, 15, 15 },       // 9  300 blancos al 6%
  { 300, 38, 0, 0 },         // 10 300 rojos al 15%
  { 150, 26, 26, 26 },       // 11 150 blancos al 10%
  { 300, 1, 1, 1 },          // 12 arcoíris quieto al 6% (los colores se calculan abajo)
};
#define CANT_CAL (sizeof(PATRONES_CAL) / sizeof(PATRONES_CAL[0]))
static uint8_t calPatron = 0;                   // 0 = apagado, 1..12
static unsigned long calHasta = 0;              // se apaga sola si la app deja de pedirla
#define PIN_ANTENA 14                          // WIFI_ANT_CONFIG de la XIAO: LOW interna, HIGH externa

Adafruit_NeoPixel tira(NUM_LEDS, PIN_DATOS, NEO_GRB + NEO_KHZ800);
I2SClass i2s;
Preferences prefs;
bool micOk = false;

// Cuadro propio a brillo completo; el brillo y el límite de corriente se aplican al mostrar
static uint8_t px[NUM_LEDS][3];
static bool alimentacion = false;
static bool alimentacionActiva() { return alimentacion; }

// ======================================================================
// Estado <-> texto (protocolo con la app)
// ======================================================================
// ---- Invitados que juegan desde su celular (invitados.cpp) ----
static uint8_t invitados = 1;                 // 0 = nadie, 1 = juegos con turnos
static uint16_t turnoSeg = 120;               // cuánto dura cada turno si hay gente esperando
static bool hayInvitado = false;              // la matriz muestra lo de un invitado (lo tuyo está guardado)
static Escena escenaGuardada;
static char textoGuardado[48];
bool invitadoActivo() { return hayInvitado; }

String estadoComoTexto() {
  // Mientras se ve el mensaje de un invitado, la app sigue viendo lo tuyo (para no pisarte nada)
  const Escena& escena = invitadoActivo() ? escenaGuardada : ::escena;
  const char* textoPanel = invitadoActivo() ? textoGuardado : ::textoPanel;
  char buf[420];
  unsigned long restan = (apagarEn && (long)(apagarEn - millis()) > 0) ? (apagarEn - millis()) / 60000UL + 1 : 0;
  snprintf(buf, sizeof(buf), "on=%d;bri=%u;modo=%u;r=%u;g=%u;b=%u;vel=%u;auto=%u;aseg=%u;sens=%u;tmr=%lu;ant=%u;"
           "esc=%u;fi=%u;an=%u;jg=%u;pal=%u;mus=%u;tc=%u;tf=%u;rot=%u;tm=%u;rm=%u;cd=%lu;inv=%u;tt=%u;lmt=%u;ctx=%s;txt=%s",
           estado.on ? 1 : 0, estado.brillo, estado.modo, estado.r, estado.g, estado.b, estado.vel,
           estado.autoOn, estado.autoSeg, estado.sens, restan, antena,
           escena.tipo, escena.fiesta, escena.anim, escena.juego, escena.paleta, escena.musica, escena.txtCol, escena.txtFondo,
           (unsigned)(rotacionMs / 1000), escena.txtModo, escena.relojModo, (unsigned long)cuentaObjetivo, invitados, turnoSeg, limiteMa, textoCuenta, textoPanel);
  return String(buf);
}

static unsigned long cambioPendienteDesde = 0;   // para guardar en flash sin gastarla
static bool reiniciarPanel = true;                // aplicar la escena (fiesta, mensaje, animación o juego)
static unsigned long pantallaHasta = 0;           // vista en vivo de la matriz en la app

void pedirCambio(const char* txt) {
  char copia[260];
  strncpy(copia, txt, sizeof(copia) - 1);
  copia[sizeof(copia) - 1] = '\0';
  bool guardar = false;
  for (char* par = strtok(copia, ";"); par; par = strtok(NULL, ";")) {
    char* igual = strchr(par, '=');
    if (!igual) continue;
    *igual = '\0';
    int v = atoi(igual + 1);
    if (strcmp(par, "diag") && strcmp(par, "pv") && strcmp(par, "hora") && strcmp(par, "pjp") && strcmp(par, "pjz") && strcmp(par, "cal") && strcmp(par, "lmt") && strncmp(par, "ny", 2)) guardar = true;
    // Cambiaste lo que muestra la matriz: los invitados esperan un rato y vuelve lo tuyo
    static const char* const ESCENA[] = { "esc", "fi", "an", "jg", "pal", "tc", "tf", "tm", "rm", "pl", "txt", "modo", "cd", "ctx" };
    for (const char* k : ESCENA) if (!strcmp(par, k)) { invitadosDuenoToca(); break; }
    if      (!strcmp(par, "on"))   estado.on = v != 0;
    else if (!strcmp(par, "bri"))  estado.brillo = constrain(v, 0, 255);
    else if (!strcmp(par, "modo")) { estado.modo = constrain(v, 0, CANT_MODOS - 1); modoActivo = estado.modo; }
    else if (!strcmp(par, "r"))    estado.r = constrain(v, 0, 255);
    else if (!strcmp(par, "g"))    estado.g = constrain(v, 0, 255);
    else if (!strcmp(par, "b"))    estado.b = constrain(v, 0, 255);
    else if (!strcmp(par, "vel"))  estado.vel = constrain(v, 1, 10);
    else if (!strcmp(par, "auto")) estado.autoOn = v ? 1 : 0;
    else if (!strcmp(par, "aseg")) estado.autoSeg = constrain(v, 5, 250);
    else if (!strcmp(par, "sens")) estado.sens = constrain(v, 1, 100);
    else if (!strcmp(par, "ant")) {
      antena = v ? 1 : 0;
      digitalWrite(PIN_ANTENA, antena ? HIGH : LOW);
      prefs.begin("matriz", false); prefs.putUChar("ant", antena); prefs.end();
    }
    else if (!strcmp(par, "diag")) diagHasta = v ? (millis() + 15000UL) | 1 : 0;   // la app lo renueva cada 5 s
    else if (!strcmp(par, "tmr"))  apagarEn = v > 0 ? (millis() + (unsigned long)v * 60000UL) | 1 : 0;
    else if (!strcmp(par, "esc")) { escena.tipo = constrain(v, 0, 7); reiniciarPanel = true; }
    else if (!strcmp(par, "fi"))  { escena.fiesta = constrain(v, 0, 31); reiniciarPanel = true; }
    else if (!strcmp(par, "an"))  { escena.anim = constrain(v, 0, 63); reiniciarPanel = true; }
    else if (!strcmp(par, "jg"))  { escena.juego = constrain(v, 0, 31); reiniciarPanel = true; }
    else if (!strcmp(par, "pal")) { escena.paleta = constrain(v, 0, 8); if (escena.tipo != ESC_JUEGO) reiniciarPanel = true; }
    else if (!strcmp(par, "mus"))   escena.musica = v ? 1 : 0;
    else if (!strcmp(par, "tc"))  { escena.txtCol = constrain(v, 0, 3); if (escena.tipo == ESC_MENSAJE) reiniciarPanel = true; }
    else if (!strcmp(par, "tf"))  { escena.txtFondo = constrain(v, 0, 5); if (escena.tipo == ESC_MENSAJE) reiniciarPanel = true; }
    else if (!strcmp(par, "rot"))   { long sg = constrain(atol(igual + 1), 0L, 36000L); rotacionMs = sg * 1000UL; escena.rotSeg = sg ? 1 : 0; prefs.begin("matriz", false); prefs.putULong("rot", sg); prefs.end(); }
    else if (!strcmp(par, "tm"))  { escena.txtModo = constrain(v, 0, 2); if (escena.tipo == ESC_MENSAJE) reiniciarPanel = true; }
    else if (!strcmp(par, "rm"))  { escena.relojModo = v ? 1 : 0; if (escena.tipo == ESC_RELOJ) reiniciarPanel = true; }
    else if (!strcmp(par, "hora")) panelHora((uint32_t)strtoul(igual + 1, NULL, 10));
    else if (!strcmp(par, "cd"))  { cuentaObjetivo = (uint32_t)strtoul(igual + 1, NULL, 10); if (escena.tipo == ESC_RELOJ) reiniciarPanel = true; }
    else if (!strcmp(par, "ctx")) { strncpy(textoCuenta, igual + 1, sizeof(textoCuenta) - 1); textoCuenta[sizeof(textoCuenta) - 1] = 0; if (escena.tipo == ESC_RELOJ) reiniciarPanel = true; }
    else if (!strcmp(par, "pl"))  { panelListaPropia(igual + 1); if (escena.tipo == ESC_FIESTA && escena.fiesta == FIESTA_PROPIA) reiniciarPanel = true; }
    else if (!strcmp(par, "inv"))   { invitados = constrain(v, 0, 1); invitadosConfig(invitados, turnoSeg); prefs.begin("matriz", false); prefs.putUChar("inv", invitados); prefs.end(); }
    else if (!strcmp(par, "tt"))    { turnoSeg = constrain(v, 30, 600); invitadosConfig(invitados, turnoSeg); prefs.begin("matriz", false); prefs.putUShort("tt", turnoSeg); prefs.end(); }
    else if (!strcmp(par, "ps"))    invitadosPasarTurno();
    else if (!strcmp(par, "pjp"))   panelProyectoIr((uint32_t)strtoul(igual + 1, NULL, 10));   // editor: ir a ese momento
    else if (!strcmp(par, "pjz"))   panelProyectoPausa(v != 0);
    else if (panelAnioNuevoParam(par, igual + 1)) {   // Año Nuevo: ny, nya, nyf (se guardan) y nyp (prueba)
      if (strcmp(par, "nyp")) { prefs.begin("matriz", false); prefs.putString(par, igual + 1); prefs.end(); }
    }
    else if (!strcmp(par, "lmt"))   { limiteMa = v <= 0 ? 0 : constrain(v, 400, 10000); prefs.begin("matriz", false); prefs.putUShort("lmt", limiteMa); prefs.end(); }
    else if (!strcmp(par, "cal"))   { calPatron = constrain(v, 0, (int)CANT_CAL); calHasta = (millis() + 60000UL) | 1; }   // la app la renueva
    else if (!strcmp(par, "pv"))    pantallaHasta = v ? (millis() + 8000UL) | 1 : 0;   // la app lo renueva mientras mira
    else if (!strcmp(par, "txt")) {
      strncpy(textoPanel, igual + 1, sizeof(textoPanel) - 1);
      textoPanel[sizeof(textoPanel) - 1] = '\0';
      if (escena.tipo == ESC_MENSAJE) reiniciarPanel = true;
    }
  }
  if (guardar) cambioPendienteDesde = millis() | 1;
}

static void cargarEstado() {
  prefs.begin("matriz", true);
  antena = prefs.getUChar("ant", 0);
  limiteMa = prefs.getUShort("lmt", 2000);
  invitados = prefs.getUChar("inv", 1);
  if (invitados > 1) invitados = 1;
  turnoSeg = prefs.getUShort("tt", 120);
  if (turnoSeg < 30 || turnoSeg > 600) turnoSeg = 120;
  if (prefs.isKey("e2") && prefs.getBytesLength("e2") == sizeof(estado)) prefs.getBytes("e2", &estado, sizeof(estado));
  if (prefs.isKey("es") && prefs.getBytesLength("es") == sizeof(escena)) prefs.getBytes("es", &escena, sizeof(escena));
  { unsigned long sg = prefs.getULong("rot", escena.rotSeg); rotacionMs = (sg > 36000 ? 0 : sg) * 1000UL; }   // antes se guardaba en la escena (hasta 250 s)
  if (prefs.isKey("pj")) { size_t n = prefs.getBytesLength("pj"); if (n && n <= 2400) { static uint8_t b[2400]; prefs.getBytes("pj", b, n); panelProyectoCargar(b, n); } }
  if (prefs.isKey("tx")) prefs.getString("tx", textoPanel, sizeof(textoPanel));
  for (const char* k : { "ny", "nya", "nyf" }) if (prefs.isKey(k)) { char v[260] = ""; prefs.getString(k, v, sizeof(v)); panelAnioNuevoParam(k, v); }
  if (prefs.isKey("pl")) prefs.getString("pl", listaPropia, sizeof(listaPropia));
  if (prefs.isKey("ctx")) prefs.getString("ctx", textoCuenta, sizeof(textoCuenta));
  cuentaObjetivo = prefs.getULong("cdo", 0);
  if (prefs.getBytesLength("dib") == sizeof(lienzo)) prefs.getBytes("dib", lienzo, sizeof(lienzo));
  bool sensVieja = !prefs.isKey("s100");   // antes la sensibilidad iba de 1 a 10
  prefs.end();
  if (sensVieja) {
    if (estado.sens >= 1 && estado.sens <= 10) estado.sens *= 10;
    prefs.begin("matriz", false);
    prefs.putUChar("s100", 1);
    prefs.end();
    cambioPendienteDesde = millis() | 1;
  }
  if (estado.modo >= CANT_MODOS) estado.modo = M_ARCOIRIS;
  if (estado.vel < 1 || estado.vel > 10) estado.vel = 5;
  if (estado.sens < 1 || estado.sens > 100) estado.sens = 50;
  if (estado.autoSeg < 5) estado.autoSeg = 30;
  modoActivo = estado.modo;
  panelListaPropia(listaPropia);
}

static bool dibujoSinGuardar = false;
static void guardarEstadoSiHaceFalta() {
  if (cambioPendienteDesde && millis() - cambioPendienteDesde > 2000 && !invitadoActivo()) {
    cambioPendienteDesde = 0;
    prefs.begin("matriz", false);
    prefs.putBytes("e2", &estado, sizeof(estado));
    prefs.putBytes("es", &escena, sizeof(escena));
    prefs.putString("tx", textoPanel);
    prefs.putString("pl", listaPropia);
    prefs.putString("ctx", textoCuenta);
    prefs.putULong("cdo", cuentaObjetivo);
    if (dibujoSinGuardar) { prefs.putBytes("dib", lienzo, sizeof(lienzo)); dibujoSinGuardar = false; }
    prefs.end();
  }
}

// ======================================================================
// Invitados: mientras juegan se guarda lo tuyo y después vuelve
// ======================================================================
static void guardarLoMio() {
  if (hayInvitado) return;   // ya estaba guardado (pasan varios jugadores seguidos)
  escenaGuardada = escena;
  memcpy(textoGuardado, textoPanel, sizeof(textoPanel));
  hayInvitado = true;
}

void terminarInvitado() {
  if (!hayInvitado) return;
  hayInvitado = false;
  escena = escenaGuardada;
  memcpy(textoPanel, textoGuardado, sizeof(textoPanel));
  reiniciarPanel = true;
  notificarEstadoBLE();
}

void invitadoMostrarTexto(const char* t) {
  guardarLoMio();
  strncpy(textoPanel, t, sizeof(textoPanel) - 1);
  textoPanel[sizeof(textoPanel) - 1] = 0;
  escena.tipo = ESC_MENSAJE;
  escena.txtCol = 0;
  escena.txtFondo = 1;   // estrellas
  reiniciarPanel = true;
}

void invitadoJugar(int jg) {
  guardarLoMio();
  escena.tipo = ESC_JUEGO;
  escena.juego = jg;
  reiniciarPanel = true;
}

// ======================================================================
// Dibujo
// ======================================================================
static int idx(int x, int y) {          // x = columna (0 = izquierda), y = fila (0 = abajo)
#if INVERTIR_X
  x = COLS - 1 - x;
#endif
#if INVERTIR_Y
  y = FILAS - 1 - y;
#endif
  return x * FILAS + ((x % 2 == 0) ? y : (FILAS - 1 - y));
}

static void ponerPx(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
  if (x < 0 || x >= COLS || y < 0 || y >= FILAS) return;
  uint8_t* p = px[idx(x, y)];
  p[0] = r; p[1] = g; p[2] = b;
}

static void sumarPx(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
  if (x < 0 || x >= COLS || y < 0 || y >= FILAS) return;
  uint8_t* p = px[idx(x, y)];
  p[0] = min(255, p[0] + r); p[1] = min(255, p[1] + g); p[2] = min(255, p[2] + b);
}

static void limpiar() { memset(px, 0, sizeof(px)); }

static void desvanecer(uint8_t cuanto) {   // 0 = nada, 255 = todo
  for (int i = 0; i < NUM_LEDS; i++)
    for (int c = 0; c < 3; c++) px[i][c] = (px[i][c] * (255 - cuanto)) >> 8;
}

static void hsv(uint16_t h, uint8_t s, uint8_t v, uint8_t& r, uint8_t& g, uint8_t& b) {
  uint32_t c = Adafruit_NeoPixel::ColorHSV(h, s, v);
  r = c >> 16; g = c >> 8; b = c;
}

// Datos para la app: corriente estimada, si se está limitando y una muestra de colores
#define MUESTRAS 12
static float maActual = 0;
static bool limitando = false;
static uint8_t muestra[MUESTRAS][3];

// Aplica brillo, limita la corriente y manda a la tira
static void mostrar() {
  uint32_t suma = 0;
  for (int i = 0; i < NUM_LEDS; i++) suma += px[i][0] + px[i][1] + px[i][2];
  float escala = ((brilloForzado ? brilloForzado : estado.brillo) / 255.0f);
  float leds = suma * escala * MA_POR_UNIDAD;   // lo que consumirían los LEDs con el brillo elegido
  // Limitador: si se pasaría del máximo, baja el brillo justo lo necesario. Baja al instante
  // (seguridad) y vuelve de a poco (~1,5 s), así no parpadea cuando la animación sube y baja.
  static float factor = 1.0f;
  float objetivo = 1.0f;
  if (limiteMa && leds > 1) objetivo = constrain(maLinealPara(limiteMa - MA_BASE) / leds, 0.0f, 1.0f);
  if (objetivo < factor) factor = objetivo; else factor = min(objetivo, factor + 0.012f);
  limitando = factor < 0.995f;
  escala *= factor;
  maActual = MA_BASE + maReal(leds * factor);
  for (int i = 0; i < NUM_LEDS; i++)
    tira.setPixelColor(i, px[i][0] * escala, px[i][1] * escala, px[i][2] * escala);
  for (int k = 0; k < MUESTRAS; k++) {   // colores sin el brillo, para la vista previa
#if ES_MATRIZ
    int i = idx(k * (COLS - 1) / (MUESTRAS - 1), FILAS / 2);   // una fila del medio, de izquierda a derecha
#else
    int i = (NUM_LEDS - 1) * k / (MUESTRAS - 1);
#endif
    memcpy(muestra[k], px[i], 3);
  }
  tira.show();
}

// "ma=1234;lim=0;m=3;p=ff0000,00ff00,..." cada ~300 ms
static void enviarTelemetria() {
  static unsigned long ultimo = 0;
  if (!bleConectado() || millis() - ultimo < 300) return;
  ultimo = millis();
  char buf[340], pan[110], inv[64];
  panelEstado(pan, sizeof(pan));
  invitadosTelemetria(inv, sizeof(inv));
  int n = snprintf(buf, sizeof(buf), "ma=%d;lim=%d;m=%u;cal=%u;%s;%s;p=", (int)(alimentacionActiva() ? maActual : 0),
                   limitando ? 1 : 0, modoActivo, calPatron, inv, pan);
  for (int k = 0; k < MUESTRAS && n < (int)sizeof(buf) - 8; k++)
    n += snprintf(buf + n, sizeof(buf) - n, "%s%02x%02x%02x", k ? "," : "", muestra[k][0], muestra[k][1], muestra[k][2]);
  enviarTelemetriaBLE(buf);
}

// ======================================================================
// Micrófono: nivel 0..1 con piso de ruido automático + detección de golpes
// ======================================================================
static float nivelMic = 0, promedioMic = 0;
static bool golpe = false;
static unsigned long ultimoGolpe = 0;

// Lectura en estéreo: así funciona aunque el pin L/R del micrófono quede a VDD o al aire
// (en ese caso el micrófono manda por el canal derecho). Se usa el canal que tenga señal.
#define MUESTRAS_MIC 256
static float muestrasMic[MUESTRAS_MIC];   // última ventana del canal usado (normalizada -1..1)
static char canalMic = 'L';
static float dbL = -140, dbR = -140;      // pico de cada canal en dBFS
static int cerosL = 100, cerosR = 100;    // % de muestras exactamente en 0
static int unosL = 0, unosR = 0;          // % de muestras "pegadas" (todo en 1)
static bool micLeidoEsteCiclo = false;
static float dbRms = -120, pisoDb = -30;   // el piso arranca alto y baja solo en ~1 s   // nivel RMS y piso de ruido en dBFS

static float bandasMic[15];          // nivel 0..1 por banda (ecualizador de la matriz, de graves a agudos)
static int glitchL = 0, glitchR = 0;   // cantidad de picos sueltos corregidos en la última ventana

// Reemplaza muestras aisladas absurdas por el promedio de sus vecinas. Devuelve cuántas arregló.
static int quitarPicos(int32_t* x, size_t n) {
  if (n < 3) return 0;
  static int32_t tmp[MUESTRAS_MIC];
  for (size_t i = 0; i < n; i++) tmp[i] = labs(x[i]);
  std::nth_element(tmp, tmp + n / 2, tmp + n);
  long umbral = (long)tmp[n / 2] * 12 + 2000;          // 12 veces la mediana (+ margen para el silencio)
  int arreglos = 0;
  for (size_t i = 0; i < n; i++) {
    long prev = i > 0 ? x[i - 1] : x[i + 1];
    long next = i + 1 < n ? x[i + 1] : x[i - 1];
    long pred = (prev + next) / 2;
    if (labs(x[i] - pred) > umbral && labs(prev - next) < umbral) { x[i] = pred; arreglos++; }
  }
  return arreglos;
}

#define BIN_MAX 80   // 80 x 62,5 Hz = 5 kHz
static void fft(float* re, float* im, int n);
// Ventana de Hann calculada una sola vez (el C6 no tiene FPU: cosf es caro)
static float ventanaHann(int i) {
  static float T[MUESTRAS_MIC]; static bool ok = false;
  if (!ok) { for (int j = 0; j < MUESTRAS_MIC; j++) T[j] = 0.5f - 0.5f * cosf(2 * PI * j / (MUESTRAS_MIC - 1)); ok = true; }
  return T[i];
}

static void leerMic() {
  golpe = false;
  micLeidoEsteCiclo = true;
  if (!micOk) { nivelMic = 0; return; }
  static int32_t s[MUESTRAS_MIC * 2];
  size_t n = i2s.readBytes((char*)s, sizeof(s)) / 8;   // pares L,R
  if (n > MUESTRAS_MIC) n = MUESTRAS_MIC;
  // Separa canales (24 bits útiles) y saca los "picos sueltos": muestras aisladas que saltan
  // muchísimo respecto de sus vecinas. El sonido real nunca hace eso (es una onda continua);
  // son errores de bits en el cable SD por ruido eléctrico o un contacto flojo.
  static int32_t chL[MUESTRAS_MIC], chR[MUESTRAS_MIC];
  for (size_t i = 0; i < n; i++) { chL[i] = s[2 * i] >> 8; chR[i] = s[2 * i + 1] >> 8; }
  glitchL = quitarPicos(chL, n);
  glitchR = quitarPicos(chR, n);
  long pkL = 0, pkR = 0;
  int zL = 0, zR = 0, oL = 0, oR = 0;
  for (size_t i = 0; i < n; i++) {
    int32_t l = chL[i], r = chR[i];
    if (l == 0) zL++; if (r == 0) zR++;
    if (l == -1) oL++; if (r == -1) oR++;
    if (labs(l) > pkL) pkL = labs(l);
    if (labs(r) > pkR) pkR = labs(r);
  }
  if (n == 0) n = 1;
  cerosL = zL * 100 / n; cerosR = zR * 100 / n; unosL = oL * 100 / n; unosR = oR * 100 / n;
  dbL = pkL > 0 ? 20.0f * log10f(pkL / 8388608.0f) : -140;
  dbR = pkR > 0 ? 20.0f * log10f(pkR / 8388608.0f) : -140;
  // Se queda con el canal que tiene señal real (con un margen para no saltar a cada rato)
  bool okL = cerosL < 90 && unosL < 90, okR = cerosR < 90 && unosR < 90;
  if (canalMic == 'L' && !okL && okR) canalMic = 'R';
  else if (canalMic == 'R' && !okR && okL) canalMic = 'L';
  int off = canalMic == 'L' ? 0 : 1;
  size_t m = n < MUESTRAS_MIC ? n : MUESTRAS_MIC;
  if (m == 0) m = 1;
  double media = 0;
  const int32_t* ch = off ? chR : chL;
  for (size_t i = 0; i < m; i++) { muestrasMic[i] = ch[i] / 8388608.0f; media += muestrasMic[i]; }
  media /= m;
  for (size_t i = 0; i < m; i++) muestrasMic[i] -= media;
  for (size_t i = m; i < MUESTRAS_MIC; i++) muestrasMic[i] = 0;
  // Espectro de esta ventana (Hann + FFT de 256 puntos = bins de 62,5 Hz)
  static float re[MUESTRAS_MIC], im[MUESTRAS_MIC];
  for (int i = 0; i < MUESTRAS_MIC; i++) {
    re[i] = muestrasMic[i] * ventanaHann(i);
    im[i] = 0;
  }
  fft(re, im, MUESTRAS_MIC);
  // Solo cuenta lo audible que importa para música/voz (62 Hz – 5 kHz), y a cada frecuencia
  // se le resta su propio ruido de fondo: así un zumbido o pitido constante (eléctrico o del
  // ambiente) no mueve nada, aunque sea fuerte. Lo que suma es lo que CAMBIA.
  const float escala = 16.0f / (3.0f * MUESTRAS_MIC * MUESTRAS_MIC);   // potencia de bins -> RMS² (Hann)
  static float ruido[BIN_MAX + 1];
  static bool ruidoIni = false;
  double exceso = 0, total = 0;
  for (int k = 1; k <= BIN_MAX; k++) {
    float pw = re[k] * re[k] + im[k] * im[k];
    if (!ruidoIni) ruido[k] = pw * 2;
    if (pw < ruido[k]) ruido[k] = ruido[k] * 0.8f + pw * 0.2f;   // baja rápido
    else               ruido[k] *= 1.003f;                       // sube lento (~20 %/s)
    if (ruido[k] < 1e-14f) ruido[k] = 1e-14f;
    total += pw;
    float e = pw - 2.5f * ruido[k];                                // ~4 dB sobre el fondo de esa banda
    if (e > 0) exceso += e;
  }
  ruidoIni = true;
  // Ecualizador: 15 bandas espaciadas en escala logarítmica entre 62 Hz y 5 kHz
  {
    float topeB = -5.0f - (estado.sens - 1) * (65.0f / 99.0f) - 8.0f;   // cada banda tiene menos energía que el total
    float baseB = topeB - 30.0f;
    int ini = 1;
    for (int bnd = 0; bnd < 15; bnd++) {
      static int FIN_T[15] = { 0 };
      if (!FIN_T[14]) for (int q = 0; q < 15; q++) FIN_T[q] = (int)roundf(powf((float)BIN_MAX, (q + 1) / 15.0f));
      int fin = FIN_T[bnd];
      if (fin <= ini) fin = ini + 1;
      if (fin > BIN_MAX + 1) fin = BIN_MAX + 1;
      double exc = 0;
      for (int k = ini; k < fin; k++) {
        float pw = re[k] * re[k] + im[k] * im[k];
        float e = pw - 2.5f * ruido[k];
        if (e > 0) exc += e;
      }
      ini = fin;
      float dbB = exc > 0 ? 10.0f * log10f((float)(exc * escala)) : -120.0f;
      float v = constrain((dbB - baseB) / (topeB - baseB), 0.0f, 1.0f);
      bandasMic[bnd] = v > bandasMic[bnd] ? v : bandasMic[bnd] * 0.85f;
    }
  }
  float db = exceso > 0 ? 10.0f * log10f((float)(exceso * escala)) : -120.0f;
  if (db < -120) db = -120;
  dbRms = db;
  pisoDb = total > 0 ? 10.0f * log10f((float)(total * escala)) : -120.0f;   // nivel total (para el diagnóstico)
  // Escala absoluta (dBFS ≈ dB SPL - 120). La sensibilidad elige qué volumen llena la barra:
  // 1 → ~110 dB SPL (muy fuerte), 10 → ~90 dB SPL (aplauso o voz alta cerca).
  // Sensibilidad 1..100 (micro a 3,3 V): qué volumen llena la barra.
  // 1 → -5 dBFS (~115 dB SPL, parlante al lado) · 50 → ~-38 (~82 dB) · 100 → -70 dBFS (~50 dB, voz baja)
  float tope = -5.0f - (estado.sens - 1) * (65.0f / 99.0f);
  float base = tope - 30.0f;
  float x = constrain((db - base) / (tope - base), 0.0f, 1.0f);
  nivelMic = (x > nivelMic) ? x : nivelMic * 0.85f;
  // Golpe (aplauso, bombo): salto brusco respecto de lo que venía sonando
  static float dbCorto = -120;
  if (db - dbCorto > 6.0f && x > 0.25f && millis() - ultimoGolpe > 150) {
    golpe = true;
    ultimoGolpe = millis();
  }
  dbCorto = dbCorto * 0.8f + db * 0.2f;
  promedioMic = promedioMic * 0.95f + x * 0.05f;
}

// ---------- Diagnóstico del micrófono para la app (espectro en 16 bandas) ----------
static bool diagActivo() { return diagHasta && (long)(diagHasta - millis()) > 0; }

static void fft(float* re, float* im, int n) {
  for (int i = 1, j = 0; i < n; i++) {           // reordenamiento por bits invertidos
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int len = 2; len <= n; len <<= 1) {
    float ang = -2.0f * PI / len, wr = cosf(ang), wi = sinf(ang);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int a = i + k, b = a + len / 2;
        float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
        re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
        float ncr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = ncr;
      }
    }
  }
}

static void enviarDiagnosticoMic() {
  static unsigned long ultimo = 0;
  if (!diagActivo() || !bleConectado() || millis() - ultimo < 120) return;
  ultimo = millis();
  static float re[MUESTRAS_MIC], im[MUESTRAS_MIC];
  for (int i = 0; i < MUESTRAS_MIC; i++) {
    float w = ventanaHann(i);   // ventana de Hann
    re[i] = muestrasMic[i] * w; im[i] = 0;
  }
  fft(re, im, MUESTRAS_MIC);
  // 16 bandas logarítmicas de ~62 Hz a 8 kHz (cada bin = 62,5 Hz)
  static const uint8_t limites[17] = {1, 2, 3, 4, 5, 6, 8, 10, 13, 16, 20, 26, 33, 42, 54, 70, 128};
  char buf[220];
  int k = snprintf(buf, sizeof(buf), "ok=%d;ch=%c;dl=%d;dr=%d;zl=%d;zr=%d;ul=%d;ur=%d;nv=%d;rm=%d;fl=%d;gl=%d;gr=%d;b=",
                   micOk ? 1 : 0, canalMic, (int)dbL, (int)dbR, cerosL, cerosR, unosL, unosR, (int)(nivelMic * 100), (int)dbRms, (int)pisoDb, glitchL, glitchR);
  for (int b = 0; b < 16; b++) {
    float suma = 0;
    for (int j = limites[b]; j < limites[b + 1]; j++) suma += sqrtf(re[j] * re[j] + im[j] * im[j]);
    float mag = suma / (limites[b + 1] - limites[b]) * 4.0f / MUESTRAS_MIC;
    int v = mag > 0 ? (int)(20.0f * log10f(mag) + 110) : 0;       // 0 = -110 dBFS, 110 = 0 dBFS
    k += snprintf(buf + k, sizeof(buf) - k, "%s%d", b ? "," : "", constrain(v, 0, 110));
  }
  enviarMicBLE(buf);
}

// ======================================================================
// Efectos (cada uno dibuja un cuadro)
// ======================================================================
static float t = 0;   // tiempo de animación (avanza según la velocidad)

static void efColor() {
  for (int i = 0; i < NUM_LEDS; i++) { px[i][0] = estado.r; px[i][1] = estado.g; px[i][2] = estado.b; }
}

static void efRespirar() {
  float k = 0.15f + 0.85f * (0.5f + 0.5f * sinf(t * 1.5f));
  for (int i = 0; i < NUM_LEDS; i++) { px[i][0] = estado.r * k; px[i][1] = estado.g * k; px[i][2] = estado.b * k; }
}

static void efArcoiris() {
  for (int x = 0; x < COLS; x++)
    for (int y = 0; y < FILAS; y++) {
      uint8_t r, g, b;
      uint16_t h = (uint16_t)(t * 8000) + (x + y) * (65536 / (COLS + FILAS));
      hsv(h, 255, 255, r, g, b);
      ponerPx(x, y, r, g, b);
    }
}

static void efVumetro() {
  limpiar();
#if ES_MATRIZ
  // Ecualizador real: cada columna es una banda (graves a la izquierda, agudos a la derecha)
  static float picos[COLS];
  for (int x = 0; x < COLS; x++) {
    float h = bandasMic[x * 15 / COLS] * FILAS;
    for (int y = 0; y < (int)h && y < FILAS; y++) {
      float k = (float)y / (FILAS - 1);
      ponerPx(x, y, 255 * k, 255 * (1 - k), 0);
    }
    picos[x] = max(picos[x] - 0.25f, h);
    if (picos[x] >= 1) ponerPx(x, min((int)picos[x], FILAS - 1), estado.r, estado.g, estado.b);
  }
#else
  // Tira: se llena desde el centro hacia las dos puntas
  int medio = FILAS / 2;
  int largo = nivelMic * medio;
  for (int i = 0; i < largo; i++) {
    float k = (float)i / medio;
    uint8_t r = 255 * k, g = 255 * (1 - k);
    ponerPx(0, medio + i, r, g, 0);
    ponerPx(0, medio - 1 - i, r, g, 0);
  }
#endif
}

static void efPulso() {
  static float brilloPulso = 0;
  if (golpe) brilloPulso = 1.0f;
  brilloPulso = max(brilloPulso * 0.88f, nivelMic * 0.35f);
  for (int i = 0; i < NUM_LEDS; i++) {
    px[i][0] = estado.r * brilloPulso; px[i][1] = estado.g * brilloPulso; px[i][2] = estado.b * brilloPulso;
  }
}

static void efFuego() {
  static uint8_t calor[COLS][FILAS];
  int enfriar = 55, chispa = 120;
  for (int x = 0; x < COLS; x++) {
    for (int y = 0; y < FILAS; y++)
      calor[x][y] = max(0, calor[x][y] - (int)random(0, ((enfriar * 10) / min(FILAS, 30)) + 2));
    for (int y = FILAS - 1; y >= 2; y--)
      calor[x][y] = (calor[x][y - 1] + calor[x][y - 2] + calor[x][y - 2]) / 3;
    if (random(255) < chispa) {
      int y = random(min(7, FILAS));
      calor[x][y] = min(255, calor[x][y] + (int)random(160, 255));
    }
    for (int y = 0; y < FILAS; y++) {
      uint8_t c = calor[x][y];
      uint8_t r, g, b;
      if (c < 85)       { r = c * 3; g = 0;               b = 0; }
      else if (c < 170) { r = 255;   g = (c - 85) * 3;    b = 0; }
      else              { r = 255;   g = 255;             b = (c - 170) * 3; }
      ponerPx(x, y, r, g, b);
    }
  }
}

static void efLluvia() {
  const int GOTAS = ES_MATRIZ ? COLS : 8;
  static float gy[ES_MATRIZ ? COLS : 8], gv[ES_MATRIZ ? COLS : 8];
  static int gx[ES_MATRIZ ? COLS : 8];
  static bool iniciado = false;
  if (!iniciado) {
    for (int i = 0; i < GOTAS; i++) { gx[i] = ES_MATRIZ ? i : 0; gy[i] = random(FILAS); gv[i] = 0.2f + random(100) / 200.0f; }
    iniciado = true;
  }
  desvanecer(ES_MATRIZ ? 70 : 40);
  for (int i = 0; i < GOTAS; i++) {
    gy[i] -= gv[i] * (estado.vel / 5.0f) * (ES_MATRIZ ? 1 : 4);
    if (gy[i] < 0) { gy[i] = FILAS - 1 + random(ES_MATRIZ ? 10 : 60); gv[i] = 0.2f + random(100) / 200.0f; }
    ponerPx(gx[i], (int)gy[i], estado.r, estado.g, estado.b);
  }
}

static void efChispas() {
  desvanecer(20);
  int cuantas = 1 + estado.vel * NUM_LEDS / 300;
  for (int i = 0; i < cuantas; i++) {
    if (random(100) < 50) {
      int k = random(NUM_LEDS);
      px[k][0] = estado.r; px[k][1] = estado.g; px[k][2] = estado.b;
    }
  }
}

static void efOndas() {
  struct Onda { float radio; uint16_t tono; bool viva; };
  static Onda ondas[6];
  static uint16_t tono = 0;
  if (golpe) {
    for (auto& o : ondas) if (!o.viva) { o = { 0, tono, true }; tono += 9000; break; }
  }
  desvanecer(60);
  float cx = (COLS - 1) / 2.0f, cy = (FILAS - 1) / 2.0f;
  float maxR = sqrtf(cx * cx + cy * cy) + 2;
  for (auto& o : ondas) {
    if (!o.viva) continue;
    o.radio += ES_MATRIZ ? 0.6f : 4.0f;
    if (o.radio > maxR) { o.viva = false; continue; }
    uint8_t r, g, b;
    hsv(o.tono, 255, 255, r, g, b);
    for (int x = 0; x < COLS; x++)
      for (int y = 0; y < FILAS; y++) {
        float d = fabsf(sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy)) - o.radio);
        float ancho = ES_MATRIZ ? 0.8f : 4.0f;
        if (d < ancho) {
          float k = 1 - d / ancho;
          sumarPx(x, y, r * k, g * k, b * k);
        }
      }
  }
}

// ======================================================================
// Programa
// ======================================================================
static void setAlimentacion(bool on) {
  if (on == alimentacion) return;
  alimentacion = on;
  digitalWrite(PIN_MATRIZ, on ? HIGH : LOW);
  if (on) delay(30);   // que se cargue el capacitor antes de mandar datos
}

void setup() {
  pinMode(PIN_MATRIZ, OUTPUT);
  digitalWrite(PIN_MATRIZ, LOW);
  pinMode(PIN_LED, OUTPUT);
  Serial.begin(115200);

  cargarEstado();
  pinMode(PIN_ANTENA, OUTPUT);
  digitalWrite(PIN_ANTENA, antena ? HIGH : LOW);
  tira.begin();
  tira.setBrightness(255);   // el brillo lo maneja mostrar()
  tira.clear();
  tira.show();

#if ES_MATRIZ
  // Barrido de prueba al arrancar: columna por columna de izquierda a derecha, de abajo hacia arriba.
  // Si se ve en otro orden, la matriz está espejada o dada vuelta (INVERTIR_X / INVERTIR_Y).
  setAlimentacion(true);
  for (int x = 0; x < COLS; x++) {
    for (int y = 0; y < FILAS; y++) {
      tira.setPixelColor(idx(x, y), 0, 30, 60);
      if (y % 4 == 3) { tira.show(); delay(4); }
    }
    tira.show();
  }
  delay(250);
  tira.clear();
  tira.show();
#endif

  i2s.setPins(MIC_SCK, MIC_WS, -1, MIC_SD);
  micOk = i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH);

  panelCargarRecords();
  iniciarBLE();
  iniciarInvitados();
  invitadosConfig(invitados, turnoSeg);
  Serial.printf("Matriz LED v%s  mic:%s\n", VERSION_FIRMWARE, micOk ? "ok" : "ERROR");
}

// Muestra un patrón de calibración tal cual (sin brillo ni límite). Los LEDs encendidos se reparten
// por toda la tira para no concentrar la corriente en un solo lado.
static void mostrarCalibracion() {
  const PatronCal& p = PATRONES_CAL[calPatron - 1];
  tira.clear();
  for (int k = 0; k < p.n && k < NUM_LEDS; k++) {
    int i = p.n >= NUM_LEDS ? k : (int)((long)k * NUM_LEDS / p.n);
    if (calPatron == CANT_CAL) {   // arcoíris quieto al 6% (máximo 15 por canal)
      float h = (float)k / NUM_LEDS * 6.0f; int s = (int)h; float f = h - s; uint8_t a = 15 * f, b = 15 * (1 - f);
      uint8_t r = 0, g = 0, bl = 0;
      switch (s % 6) { case 0: r = 15; g = a; break; case 1: r = b; g = 15; break; case 2: g = 15; bl = a; break;
                       case 3: g = b; bl = 15; break; case 4: r = a; bl = 15; break; default: r = 15; bl = b; }
      tira.setPixelColor(i, r, g, bl);
    } else tira.setPixelColor(i, p.r, p.g, p.b);
  }
  tira.show();
}

// Modo automático: cambia de efecto cada estado.autoSeg segundos
static void manejarAutomatico() {
  static unsigned long desde = 0;
  if (!estado.autoOn) { modoActivo = estado.modo; desde = millis(); return; }
  if (millis() - desde >= estado.autoSeg * 1000UL) {
    desde = millis();
    do {
      modoActivo = (modoActivo + 1) % CANT_MODOS;
    } while (!micOk && (modoActivo == M_VUMETRO || modoActivo == M_PULSO || modoActivo == M_ONDAS));
  }
}

// Apagado programado desde la app
static void manejarTimer() {
  static unsigned long ultimoAviso = 0;
  if (!apagarEn) return;
  if ((long)(millis() - apagarEn) >= 0) {
    apagarEn = 0;
    estado.on = false;
    cambioPendienteDesde = millis() | 1;
    notificarEstadoBLE();
  } else if (millis() - ultimoAviso > 60000UL) {   // la app ve los minutos que faltan
    ultimoAviso = millis();
    notificarEstadoBLE();
  }
}

// Vista en vivo para la app: la matriz entera en RGB444 (450 bytes), ~6 veces por segundo
static void enviarPantalla() {
  static unsigned long ultimo = 0;
  if (!pantallaHasta || (long)(pantallaHasta - millis()) <= 0 || !bleConectado()) return;
  if (millis() - ultimo < 70) return;   // ~14 cuadros por segundo
  ultimo = millis();
  static uint8_t buf[1 + COLS * FILAS * 3 / 2 + 1];
  buf[0] = 'F';
  bool on = estado.on && estado.brillo;
  auto c4 = [&](int x, int ys, int ch) -> uint8_t {   // ys = fila desde arriba
    if (!on) return 0;
    return px[idx(x, FILAS - 1 - ys)][ch] >> 4;
  };
  for (int p = 0; p < COLS * FILAS; p += 2) {
    int x0 = p % COLS, y0 = p / COLS, x1 = (p + 1) % COLS, y1 = (p + 1) / COLS;
    uint8_t* q = buf + 1 + p / 2 * 3;
    q[0] = (c4(x0, y0, 0) << 4) | c4(x0, y0, 1);
    q[1] = (c4(x0, y0, 2) << 4) | (p + 1 < COLS * FILAS ? c4(x1, y1, 0) : 0);
    q[2] = p + 1 < COLS * FILAS ? (c4(x1, y1, 1) << 4) | c4(x1, y1, 2) : 0;
  }
  enviarPantallaBLE(buf, 1 + COLS * FILAS * 3 / 2);
}

// El power bank se apaga solo si el consumo es muy bajo (~40 mA con la tira apagada).
// Con pulsos no alcanzó, así que con la tira "apagada" la alimentación queda prendida con
// todos los LEDs en negro: los 300 chips consumen ~150-200 mA en reposo y el power bank no se corta.
// No se ve nada. (Para cortar la alimentación de verdad poné KEEPALIVE en 0.)
#define KEEPALIVE 1
static bool pulsoPB = false;   // compatibilidad: true = la tira está "apagada" pero alimentada
static void mantenerPowerBank(bool refrescar = true) {
#if KEEPALIVE
  static unsigned long ultimoNegro = 0;
  if (!pulsoPB || !alimentacion) {          // recién se apagó: borrar lo que mostraba
    pulsoPB = true;
    setAlimentacion(true);
    tira.clear(); tira.show();
    ultimoNegro = millis();
  } else if (refrescar && millis() - ultimoNegro > 1000) {   // refrescar el negro por si algún LED quedó con ruido
    ultimoNegro = millis();
    tira.clear(); tira.show();
  }
#else
  if (alimentacion) { tira.clear(); tira.show(); setAlimentacion(false); }
#endif
}

static_assert(!ES_MATRIZ || (COLS == PANEL_W && FILAS == PANEL_H), "El panel espera 15x20");

// Fiestas, mensajes, animaciones y juegos (motor del panel)
static void cuadroPanel() {
  if (reiniciarPanel) { reiniciarPanel = false; panelArrancar(); }
  static unsigned long ultimoPanel = 0;
  bool golpeAhora = false;
  if (panelNecesitaMic() && micOk) {
    leerMic();   // ~16 ms: marca el ritmo
    golpeAhora = golpe;
    if (diagActivo()) enviarDiagnosticoMic();
  } else if (millis() - ultimoPanel < 16) { delay(1); return; }
  ultimoPanel = millis();
  float v = estado.vel <= 5 ? 0.3f + (estado.vel - 1) * 0.175f : 1.0f + (estado.vel - 5) * 0.3f;
  panelTick(millis(), golpeAhora, micOk, bandasMic, v, estado.r, estado.g, estado.b);
  float fm = panelFactorMusica();
  for (int y = 0; y < FILAS; y++)
    for (int x = 0; x < COLS; x++) {
      uint8_t r, g, b;
      panelPixel(x, FILAS - 1 - y, r, g, b);   // el panel cuenta las filas desde arriba
      ponerPx(x, y, r * fm, g * fm, b * fm);
    }
  mostrar();
}

void loop() {
  manejarBLE();
  manejarInvitados();
  guardarEstadoSiHaceFalta();
  manejarTimer();
  manejarAutomatico();
  if (panelProyectoNuevo()) { size_t n; const uint8_t* d = panelProyectoDatos(n); prefs.begin("matriz", false); prefs.putBytes("pj", d, n); prefs.end(); }
  if (panelDibujoCambio()) { dibujoSinGuardar = true; cambioPendienteDesde = millis() | 1; }
  if (panelCambioSolo()) notificarEstadoBLE();   // la animación rotó sola: que la app la marque
  enviarPantalla();
  enviarTelemetria();
  micLeidoEsteCiclo = false;

  // LED de la XIAO: fijo con el celular conectado, parpadeando sin conexión
  digitalWrite(PIN_LED, bleConectado() ? LOW : ((millis() / 500) % 2 ? HIGH : LOW));

  // Durante la actualización: tira apagada y nada de efectos
  if (estaActualizandoOTA()) {
    mantenerPowerBank(false);   // que no se apague el power bank en el medio de la actualización
    delay(5);
    return;
  }

  // Diagnóstico del micrófono: se escucha aunque la tira esté apagada o en un modo sin sonido
  bool modoConMic = escena.tipo != ESC_BASICO ? (escena.musica != 0)
                                              : (modoActivo == M_VUMETRO || modoActivo == M_PULSO || modoActivo == M_ONDAS);
  if (diagActivo() && !(estado.on && estado.brillo && modoConMic)) leerMic();
  if (diagActivo() && micLeidoEsteCiclo) enviarDiagnosticoMic();

  // Calibración de corriente: patrón fijo hasta que la app la apague (o 1 minuto sin noticias)
  if (calPatron) {
    if ((long)(millis() - calHasta) >= 0 || !bleConectado()) calPatron = 0;
    else {
      pulsoPB = false; setAlimentacion(true);
      static unsigned long ultimoCal = 0;
      if (millis() - ultimoCal > 100) { ultimoCal = millis(); mostrarCalibracion(); }
      delay(5);
      return;
    }
  }

  // Año Nuevo: los últimos 30 s y el festejo se ven SIEMPRE (aunque esté apagada o en Básico).
  // Los avisos ("FALTAN 10 MINUTOS") se ven si está prendida (en Básico, sobre negro).
  bool anToma = panelAnioNuevoToma();
  if (anToma || (estado.on && estado.brillo && escena.tipo == ESC_BASICO && panelAnioNuevoAviso())) {
    pulsoPB = false; setAlimentacion(true);
    if (!estado.on || !estado.brillo) brilloForzado = estado.brillo ? estado.brillo : 90;
    cuadroPanel();
    brilloForzado = 0;
    return;
  }

  if (!estado.on || estado.brillo == 0) {
    mantenerPowerBank();
    limpiar();
    memset(muestra, 0, sizeof(muestra));
    delay(10);
    return;
  }
  pulsoPB = false;
  setAlimentacion(true);

  if (escena.tipo != ESC_BASICO) { cuadroPanel(); return; }

  static unsigned long ultimoCuadro = 0;
  bool usaMic = modoActivo == M_VUMETRO || modoActivo == M_PULSO || modoActivo == M_ONDAS;
  if (usaMic) {
    leerMic();   // tarda ~16 ms: marca el ritmo de los cuadros
    if (diagActivo()) enviarDiagnosticoMic();
  } else {
    if (millis() - ultimoCuadro < 16) { delay(1); return; }   // ~60 cuadros por segundo
  }
  float dt = (millis() - ultimoCuadro) / 1000.0f;
  ultimoCuadro = millis();
  t += dt * (estado.vel / 5.0f);

  switch (modoActivo) {
    case M_COLOR:    efColor();    break;
    case M_RESPIRAR: efRespirar(); break;
    case M_ARCOIRIS: efArcoiris(); break;
    case M_VUMETRO:  efVumetro();  break;
    case M_PULSO:    efPulso();    break;
    case M_FUEGO:    efFuego();    break;
    case M_LLUVIA:   efLluvia();   break;
    case M_CHISPAS:  efChispas();  break;
    case M_ONDAS:    efOndas();    break;
  }
  mostrar();
}
