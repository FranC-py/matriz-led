// Invitados: tus amigos juegan desde su celular con turnos.
// La matriz arma una red WiFi propia. El QR tiene la red y la clave: al escanearlo el celular se conecta
// solo y se abre la página de juego (portal cautivo, como en los WiFi de los bares). No hace falta internet.
#include "invitados.h"
#include "estado.h"
#include "panel.h"
#include "ota.h"
#include "pagina_juego.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>

// ¡NO cambiar! Están dentro del QR: si cambian, el QR deja de servir.
#define RED_SSID  "MatrizLED-Juegos"
#define RED_CLAVE "9pxwsrcsb8"

#define MAX_FILA        8        // la red acepta 8 celulares; la fila también
#define SEG_ELEGIR      15       // para elegir el juego
#define SEG_INACTIVO    30       // sin tocar nada en tu turno (y hay gente esperando) -> pierde el turno
#define SEG_PERDIDO     10       // el celular dejó de preguntar (se fue, cerró la página)
#define SEG_PAUSA_DUENO 60       // tocaste algo en tu app: los invitados esperan un rato
#define SEG_GRACIA      15       // se terminó el tiempo en el medio de una partida: un poco más para terminarla

struct Jugador { char id[13]; char nombre[11]; unsigned long visto; };
static Jugador fila[MAX_FILA];
static int enFila = 0;

enum { T_NADA, T_ELEGIR, T_JUGANDO };
static int turno = T_NADA;
static unsigned long turnoDesde = 0, turnoHasta = 0, ultimoToque = 0, pausaHasta = 0;
static uint8_t nivel = 1;          // 0 = sin invitados, 1 = juegos con turnos
static uint16_t turnoSeg = 120;
static long quedaMs = 0;           // si volvió a elegir otro juego: lo que le quedaba del turno

// Resultado del último turno de cada uno (para mostrarle cómo le fue)
struct Resultado { char id[13]; int pts; char motivo[24]; };
static Resultado resultados[MAX_FILA];
static int proxResultado = 0;

static WebServer server(80);
static DNSServer dns;
static bool redPrendida = false;
// IP "pública" a propósito: Android ignora el aviso de portal si la dirección es privada (192.168.x.x)
// y entonces no abre la página sola. Con 4.3.2.1 la detecta como portal y abre el joystick.
static const IPAddress IP_RED(4, 3, 2, 1);

// ---------------------------------------------------------------- fila
static int buscar(const char* id) {
  for (int i = 0; i < enFila; i++) if (!strcmp(fila[i].id, id)) return i;
  return -1;
}
static void quitar(int i) {
  if (i < 0 || i >= enFila) return;
  for (int j = i; j < enFila - 1; j++) fila[j] = fila[j + 1];
  enFila--;
}
static void guardarResultado(const char* id, int pts, const char* motivo) {
  Resultado& r = resultados[proxResultado];
  proxResultado = (proxResultado + 1) % MAX_FILA;
  strncpy(r.id, id, sizeof(r.id) - 1); r.id[sizeof(r.id) - 1] = 0;
  r.pts = pts;
  strncpy(r.motivo, motivo, sizeof(r.motivo) - 1); r.motivo[sizeof(r.motivo) - 1] = 0;
}
static const Resultado* resultadoDe(const char* id) {
  for (auto& r : resultados) if (r.id[0] && !strcmp(r.id, id)) return &r;
  return nullptr;
}
static void olvidarResultado(const char* id) {
  for (auto& r : resultados) if (!strcmp(r.id, id)) r.id[0] = 0;
}

static void terminarTurno(const char* motivo, bool vuelveAlPrincipio = false) {
  if (turno == T_NADA || enFila == 0) { turno = T_NADA; return; }
  int gs, pts, rec; panelJuegoInfo(gs, pts, rec);
  if (vuelveAlPrincipio) {
    turno = T_NADA;            // sigue primero en la fila, retoma después de la pausa
  } else {
    guardarResultado(fila[0].id, turno == T_JUGANDO ? pts : 0, motivo);
    quitar(0);
    turno = T_NADA;
  }
  if (enFila == 0 || vuelveAlPrincipio) terminarInvitado();   // vuelve lo que tenías en la matriz
}

static void empezarTurno() {
  quedaMs = 0;
  turno = T_ELEGIR;
  turnoDesde = millis();
  ultimoToque = millis();
  char t[32];
  if (fila[0].nombre[0]) snprintf(t, sizeof(t), "TURNO DE %s", fila[0].nombre);
  else snprintf(t, sizeof(t), "SIGUIENTE JUGADOR");
  invitadoMostrarTexto(t);
}

static void elegirJuego(int jg) {
  if (turno != T_ELEGIR) return;
  if (jg < 0 || jg >= panelCantJuegos()) jg = random(panelCantJuegos());
  invitadoJugar(jg);
  turno = T_JUGANDO;
  turnoDesde = millis();
  turnoHasta = millis() + (quedaMs > 0 ? (unsigned long)quedaMs : (unsigned long)turnoSeg * 1000UL);
  quedaMs = 0;
  ultimoToque = millis();
}

// Dejar la partida y volver a la lista de juegos (sigue su turno con el tiempo que le quedaba)
static void volverAElegir() {
  if (turno != T_JUGANDO) return;
  quedaMs = (long)(turnoHasta - millis());
  if (quedaMs < 15000) quedaMs = 15000;   // que le quede un ratito para el otro juego
  turno = T_ELEGIR;
  turnoDesde = millis();
  ultimoToque = millis();
  invitadoMostrarTexto("ELIGIENDO OTRO JUEGO");
}

// ---------------------------------------------------------------- red WiFi + página
static void prenderRed() {
  if (redPrendida) return;
  WiFi.mode(WIFI_AP);
  // La matriz es el DNS de la red: así cualquier página que pida el celu termina en el joystick
  WiFi.softAPConfig(IP_RED, IP_RED, IPAddress(255, 255, 255, 0), IPAddress(4, 3, 2, 10), IP_RED);
  WiFi.softAP(RED_SSID, RED_CLAVE, 6, 0, MAX_FILA);
  WiFi.setTxPower(WIFI_POWER_11dBm);    // alcance de varios metros sin gastar de más
  dns.start(53, "*", IP_RED);            // cualquier dirección -> la matriz (así se abre sola la página)
  server.begin();
  redPrendida = true;
}
static void apagarRed() {
  if (!redPrendida) return;
  server.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  redPrendida = false;
}

static void limpiarNombre(const String& de, char* a, size_t n) {
  size_t j = 0;
  for (size_t i = 0; i < de.length() && j < n - 1; i++) {
    char c = de[i];
    if (c >= 'a' && c <= 'z') c -= 32;
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c == ' ' && j > 0)) a[j++] = c;
  }
  while (j > 0 && a[j - 1] == ' ') j--;
  a[j] = 0;
}

static void mandarPagina() {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html; charset=utf-8", (const char*)PAGINA_JUEGO_GZ, PAGINA_JUEGO_LARGO);
}
static void aLaPagina() {   // los chequeos de "¿hay internet?" de Android/Windows: redirigir abre la página sola
  server.sendHeader("Location", "http://4.3.2.1/", true);
  server.send(302, "text/plain", "");
}

static void responderEstado(const char* id) {
  int i = id[0] ? buscar(id) : -1;
  if (i >= 0) fila[i].visto = millis();
  int gs, pts, rec; panelJuegoInfo(gs, pts, rec);
  const char* fase;
  if (nivel == 0) fase = "cerrado";
  else if (!estado.on || estado.brillo == 0) fase = "apagada";
  else if (i == 0 && turno == T_ELEGIR) fase = "elegir";
  else if (i == 0 && turno == T_JUGANDO) fase = "jugando";
  else if (i >= 0) fase = "fila";
  else if (resultadoDe(id)) fase = "fin";
  else fase = "fuera";
  long resta = 0;
  if (turno == T_ELEGIR) resta = SEG_ELEGIR - (long)(millis() - turnoDesde) / 1000;
  else if (turno == T_JUGANDO) resta = ((long)(turnoHasta - millis())) / 1000;
  if (resta < 0) resta = 0;
  long pausa = (long)(pausaHasta - millis()) > 0 ? (long)(pausaHasta - millis()) / 1000 : 0;
  const Resultado* r = resultadoDe(id);
  char buf[360];
  snprintf(buf, sizeof(buf),
           "{\"f\":\"%s\",\"pos\":%d,\"n\":%d,\"resta\":%ld,\"turno\":%u,\"jg\":%u,\"gs\":%d,\"pts\":%d,\"rec\":%d,"
           "\"ahora\":\"%s\",\"pausa\":%ld,\"otros\":%d,\"rpts\":%d,\"rmot\":\"%s\"}",
           fase, i, enFila, resta, turnoSeg, escena.juego, gs, pts, rec,
           (enFila > 0 && turno != T_NADA) ? fila[0].nombre : "", pausa, enFila - (i >= 0 ? 1 : 0),
           r ? r->pts : 0, r ? r->motivo : "");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", buf);
}

static void configurarServidor() {
  server.on("/", mandarPagina);
  server.on("/hotspot-detect.html", mandarPagina);          // iPhone / Mac
  server.on("/library/test/success.html", mandarPagina);
  server.on("/generate_204", aLaPagina);                    // Android
  server.on("/gen_204", aLaPagina);
  server.on("/connecttest.txt", aLaPagina);                 // Windows
  server.on("/ncsi.txt", aLaPagina);
  server.on("/canonical.html", aLaPagina);                  // Firefox
  server.on("/e", []() { responderEstado(server.arg("id").c_str()); });
  server.on("/fila", []() {
    String id = server.arg("id");
    if (id.length() < 4 || nivel == 0) { server.send(200, "text/plain", "NO"); return; }
    olvidarResultado(id.c_str());
    int i = buscar(id.c_str());
    if (i < 0) {
      if (enFila >= MAX_FILA) { server.send(200, "text/plain", "LLENA"); return; }
      Jugador& j = fila[enFila++];
      strncpy(j.id, id.c_str(), sizeof(j.id) - 1); j.id[sizeof(j.id) - 1] = 0;
      i = enFila - 1;
    }
    limpiarNombre(server.arg("n"), fila[i].nombre, sizeof(fila[i].nombre));
    fila[i].visto = millis();
    server.send(200, "text/plain", "OK");
  });
  server.on("/salir", []() {
    int i = buscar(server.arg("id").c_str());
    if (i == 0 && turno != T_NADA) terminarTurno("Saliste");
    else quitar(i);
    olvidarResultado(server.arg("id").c_str());
    server.send(200, "text/plain", "OK");
  });
  server.on("/j", []() {
    if (buscar(server.arg("id").c_str()) == 0) { fila[0].visto = millis(); elegirJuego(server.arg("g").toInt()); }
    server.send(200, "text/plain", "OK");
  });
  server.on("/volver", []() {
    if (buscar(server.arg("id").c_str()) == 0) { fila[0].visto = millis(); volverAElegir(); }
    server.send(200, "text/plain", "OK");
  });
  server.on("/b", []() {
    String c = server.arg("c");
    if (buscar(server.arg("id").c_str()) == 0 && turno == T_JUGANDO && c.length() == 1 && strchr("UDLRA", c[0])) {
      fila[0].visto = millis();
      ultimoToque = millis();
      panelBoton(c[0]);
    }
    server.send(200, "text/plain", "OK");
  });
  server.on("/redirect", aLaPagina);                        // Xiaomi
  server.on("/success.txt", aLaPagina);
  server.on("/fwlink", aLaPagina);
  server.onNotFound(aLaPagina);
}

// ---------------------------------------------------------------- API
void iniciarInvitados() {
  configurarServidor();
}

void invitadosConfig(uint8_t nuevoNivel, uint16_t seg) {
  nivel = nuevoNivel > 1 ? 1 : nuevoNivel;
  turnoSeg = seg < 30 ? 30 : (seg > 600 ? 600 : seg);
}

void invitadosDuenoToca() {
  if (turno == T_NADA && !invitadoActivo()) return;
  if (turno != T_NADA) terminarTurno("", true);   // el que jugaba queda primero y retoma después
  terminarInvitado();
  pausaHasta = (millis() + SEG_PAUSA_DUENO * 1000UL) | 1;
}

void invitadosPasarTurno() {
  if (turno != T_NADA) terminarTurno("El dueño pasó el turno");
}

bool invitadoJugando() { return turno != T_NADA; }

void invitadosTelemetria(char* buf, size_t n) {
  long resta = turno == T_JUGANDO ? (long)(turnoHasta - millis()) / 1000 : 0;
  if (resta < 0) resta = 0;
  snprintf(buf, n, "gq=%d;gt=%ld;gj=%d;gn=%s", enFila, resta, turno == T_NADA ? 0 : 1,
           (turno != T_NADA && enFila) ? (fila[0].nombre[0] ? fila[0].nombre : "ALGUIEN") : "");
}

void manejarInvitados() {
  // La red solo está prendida si aceptás invitados (y nunca durante una actualización)
  bool quiereRed = nivel > 0 && !estaActualizandoOTA();
  if (quiereRed) prenderRed(); else apagarRed();
  if (nivel == 0 && (enFila || turno != T_NADA)) { terminarTurno("Se cerró"); enFila = 0; }
  if (!redPrendida) return;

  server.handleClient();
  unsigned long ahora = millis();

  // Celulares que se fueron
  for (int i = enFila - 1; i >= 0; i--) {
    if (ahora - fila[i].visto > SEG_PERDIDO * 1000UL) {
      if (i == 0 && turno != T_NADA) terminarTurno("Se cortó la conexión");
      else quitar(i);
    }
  }

  bool prendida = estado.on && estado.brillo > 0;
  if (!prendida) { if (turno != T_NADA) terminarTurno("", true); return; }
  if (pausaHasta && (long)(ahora - pausaHasta) >= 0) pausaHasta = 0;

  if (turno == T_NADA) {
    if (enFila > 0 && !pausaHasta) empezarTurno();
    return;
  }
  if (turno == T_ELEGIR) {
    if (ahora - turnoDesde > SEG_ELEGIR * 1000UL) elegirJuego(-1);   // no eligió: uno al azar
    return;
  }
  // Jugando
  bool hayEsperando = enFila > 1;
  static bool habiaEsperando = false;
  if (hayEsperando && !habiaEsperando) ultimoToque = ahora;   // recién llegó alguien: el contador de inactividad arranca ahora
  habiaEsperando = hayEsperando;
  if (!hayEsperando) {
    // Nadie espera: sigue jugando lo que quiera
    if ((long)(turnoHasta - ahora) < 30000L) turnoHasta = ahora + 30000UL;
    return;
  }
  if (ahora - ultimoToque > SEG_INACTIVO * 1000UL) { terminarTurno("No tocaste nada"); return; }
  if ((long)(ahora - turnoHasta) >= 0) {
    int gs, pts, rec; panelJuegoInfo(gs, pts, rec);
    bool enPartida = gs == 1 || gs == 2;
    if (!enPartida || (long)(ahora - turnoHasta) > SEG_GRACIA * 1000L) terminarTurno("Se terminó tu tiempo");
  }
}
