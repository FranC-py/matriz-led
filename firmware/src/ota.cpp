#include "ota.h"
#include <Update.h>
#include <freertos/FreeRTOS.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>
#include "inflar.h"

// OTA rápida: el Bluetooth solo copia lo que llega a un buffer en RAM y una tarea aparte
// lo escribe en la flash. Así, mientras la flash borra un sector (~40 ms), el Bluetooth
// sigue recibiendo sin frenar al celular.

#define TIEMPO_ESPERA_REINICIO_MS 1000
#define TAM_BUFFER   (48 * 1024)
#define TAM_ESCRITURA 4096

static volatile bool otaEnCurso = false;
static volatile bool errorEscritura = false;
static bool reinicioPendiente = false;
static unsigned long tiempoFinOTA = 0;
static size_t tamanoTotalEsperado = 0;
static volatile size_t bytesRecibidos = 0;
static volatile size_t bytesEscritos = 0;

static StreamBufferHandle_t buffer = NULL;
static TaskHandle_t tareaEscritura = NULL;

// ---- Modo comprimido (firmware 1.10.1+): el celular manda el firmware comprimido (deflate, ~40% menos)
// y acá se descomprime al vuelo mientras se escribe en la flash.
static volatile bool modoZ = false, zTerminado = false, zOk = false;
static size_t tamanoComprimido = 0;
static Inflador inflador;
static uint8_t entrada[TAM_ESCRITURA]; static size_t entLen = 0, entIdx = 0; static size_t consumidos = 0;
static int leerByteZ(void*) {
  if (entIdx >= entLen) {
    entIdx = entLen = 0;
    while (!entLen) {
      if (!otaEnCurso || errorEscritura || consumidos >= tamanoComprimido) return -1;
      entLen = xStreamBufferReceive(buffer, entrada, sizeof(entrada), pdMS_TO_TICKS(50));
    }
  }
  consumidos++;
  return entrada[entIdx++];
}
static bool escribirZ(void*, const uint8_t* d, size_t n) {
  if (!otaEnCurso || Update.write((uint8_t*)d, n) != n) return false;
  bytesEscritos += n; return true;
}

static void tareaEscribirFlash(void*) {
  static uint8_t bloque[TAM_ESCRITURA];
  for (;;) {
    if (otaEnCurso && modoZ && !zTerminado) {
      inflador.leerByte = leerByteZ; inflador.escribir = escribirZ; inflador.ctx = nullptr;
      bool ok = inflador.correr();
      zOk = ok && consumidos == tamanoComprimido && bytesEscritos == tamanoTotalEsperado;
      if (!zOk) errorEscritura = true;
      zTerminado = true;
      continue;
    }
    size_t n = xStreamBufferReceive(buffer, bloque, sizeof(bloque), pdMS_TO_TICKS(50));
    if (n > 0 && otaEnCurso && !errorEscritura) {
      if (modoZ) { if (!zTerminado) { memcpy(entrada, bloque, min(n, sizeof(entrada))); entLen = min(n, sizeof(entrada)); entIdx = 0; } continue; }
      if (Update.write(bloque, n) != n) errorEscritura = true;
      else bytesEscritos += n;
    }
  }
}

static void resetearVariablesOTA() {
  otaEnCurso = false;
  tamanoTotalEsperado = 0;
  bytesRecibidos = 0;
  bytesEscritos = 0;
  errorEscritura = false;
  modoZ = false; zTerminado = false; zOk = false; tamanoComprimido = 0; consumidos = 0; entLen = entIdx = 0;
  if (buffer) xStreamBufferReset(buffer);
}

bool iniciarActualizacionOTA(size_t tamanoTotal) { return iniciarActualizacionOTAZ(tamanoTotal, 0); }

// comprimido = 0: llega tal cual. Si no, llegan "comprimido" bytes que se descomprimen a "tamanoTotal"
bool iniciarActualizacionOTAZ(size_t tamanoTotal, size_t comprimido) {
  if (otaEnCurso) { otaEnCurso = false; delay(120); Update.abort(); }   // que la tarea suelte lo anterior
  if (buffer == NULL) buffer = xStreamBufferCreate(TAM_BUFFER, 1);
  if (tareaEscritura == NULL)
    xTaskCreate(tareaEscribirFlash, "ota_flash", 12288, NULL, configMAX_PRIORITIES - 3, &tareaEscritura);   // descomprimir + escribir la flash necesita pila (con 4 KB se reiniciaba)
  resetearVariablesOTA();
  size_t tamano = (tamanoTotal > 0) ? tamanoTotal : UPDATE_SIZE_UNKNOWN;
  if (buffer == NULL || !Update.begin(tamano, U_FLASH)) {
    resetearVariablesOTA();
    return false;
  }
  tamanoTotalEsperado = tamanoTotal;
  if (comprimido) { tamanoComprimido = comprimido; modoZ = true; }
  reinicioPendiente = false;
  otaEnCurso = true;
  return true;
}

// Lo llama el Bluetooth con cada paquete: solo lo copia al buffer (si está lleno, espera)
bool escribirBloqueOTA(uint8_t* datos, size_t longitud) {
  if (!otaEnCurso || errorEscritura || datos == NULL || longitud == 0) return false;
  size_t enviados = 0;
  unsigned long t0 = millis();
  while (enviados < longitud) {
    enviados += xStreamBufferSend(buffer, datos + enviados, longitud - enviados, pdMS_TO_TICKS(200));
    if (millis() - t0 > 3000) { cancelarActualizacionOTA(); return false; }
  }
  bytesRecibidos += longitud;
  return true;
}

bool finalizarActualizacionOTA() {
  if (!otaEnCurso) return false;
  // Espera a que la tarea termine de escribir todo lo que quedó en el buffer
  unsigned long t0 = millis();
  if (modoZ) {
    while (!zTerminado && !errorEscritura && millis() - t0 < 8000) delay(5);
    if (!zTerminado || !zOk || errorEscritura || !Update.end(true)) { otaEnCurso = false; delay(120); Update.abort(); resetearVariablesOTA(); return false; }
    otaEnCurso = false; reinicioPendiente = true; tiempoFinOTA = millis();
    return true;
  }
  while (bytesEscritos < bytesRecibidos && !errorEscritura && millis() - t0 < 5000) delay(5);
  if (errorEscritura || bytesEscritos < bytesRecibidos || !Update.end(true)) {
    Update.abort();
    resetearVariablesOTA();
    return false;
  }
  otaEnCurso = false;
  reinicioPendiente = true;
  tiempoFinOTA = millis();
  return true;
}

void cancelarActualizacionOTA() {
  bool estaba = otaEnCurso;
  otaEnCurso = false;
  if (estaba) Update.abort();
  resetearVariablesOTA();
}

int obtenerProgresoOTA() {
  size_t tot = modoZ ? tamanoComprimido : tamanoTotalEsperado;
  if (tot == 0) return 0;
  int p = (int)((bytesRecibidos * 100ULL) / tot);
  return p > 100 ? 100 : p;
}

bool estaActualizandoOTA() { return otaEnCurso; }

void manejarReinicioOTA() {
  if (reinicioPendiente && millis() - tiempoFinOTA >= TIEMPO_ESPERA_REINICIO_MS) {
    reinicioPendiente = false;
    ESP.restart();
  }
}
