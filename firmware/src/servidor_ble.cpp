#include "servidor_ble.h"
#include "estado.h"
#include "ota.h"
#include "panel.h"
#include "invitados.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include "sdkconfig.h"
#if defined(CONFIG_NIMBLE_ENABLED) || defined(CONFIG_BT_NIMBLE_ENABLED)
#include "host/ble_gap.h"
#define CON_NIMBLE 1
#endif

// UUIDs propios de la matriz (la app usa los mismos)
#define SERVICIO_UUID        "6e5a0001-3c1f-4b8e-9d2a-7a1c0f4b2e10"
#define CAR_CONFIG_UUID      "6e5a0002-3c1f-4b8e-9d2a-7a1c0f4b2e10"  // leer / escribir / notificar la config
#define CAR_MODOS_UUID       "6e5a0003-3c1f-4b8e-9d2a-7a1c0f4b2e10"  // lista de modos (solo lectura)
#define CAR_OTA_VERSION_UUID "6e5a0004-3c1f-4b8e-9d2a-7a1c0f4b2e10"
#define CAR_OTA_CONTROL_UUID "6e5a0005-3c1f-4b8e-9d2a-7a1c0f4b2e10"
#define CAR_OTA_DATOS_UUID   "6e5a0006-3c1f-4b8e-9d2a-7a1c0f4b2e10"
#define CAR_TELEMETRIA_UUID  "6e5a0007-3c1f-4b8e-9d2a-7a1c0f4b2e10"
#define CAR_MIC_UUID         "6e5a0008-3c1f-4b8e-9d2a-7a1c0f4b2e10"  // notificar: diagnóstico del micrófono
#define CAR_BOTON_UUID       "6e5a0009-3c1f-4b8e-9d2a-7a1c0f4b2e10"  // escribir: botones del gamepad (U D L R A)
#define CAR_DIBUJO_UUID      "6e5a000a-3c1f-4b8e-9d2a-7a1c0f4b2e10"  // escribir: dibujo ('F' cuadro, 'P' pixeles, 'C' borrar)
#define CAR_PANTALLA_UUID    "6e5a000b-3c1f-4b8e-9d2a-7a1c0f4b2e10"  // notificar: lo que muestra la matriz (RGB444)
#define MAX_CONEXIONES 1   // solo tu app (los invitados entran por WiFi, ver invitados.cpp)

static BLEServer*         pServer = NULL;
static BLECharacteristic* pConfig = NULL;
static BLECharacteristic* pModos = NULL;
static BLECharacteristic* pOtaVersion = NULL;
static BLECharacteristic* pOtaControl = NULL;
static BLECharacteristic* pOtaDatos = NULL;
static BLECharacteristic* pTelemetria = NULL;
static BLECharacteristic* pMic = NULL;
static BLECharacteristic* pBoton = NULL;
static QueueHandle_t colaBotones = NULL;
static BLECharacteristic* pDibujo = NULL;
static BLECharacteristic* pPantalla = NULL;
struct PaqueteDibujo { uint16_t n; uint8_t d[464]; };
static QueueHandle_t colaDibujo = NULL;

static volatile int conexiones = 0;
#define conectado (conexiones > 0)
static volatile uint16_t conexionOTA = 0xFFFF;   // quién está pasando la actualización
static volatile bool reanunciar = false;
static unsigned long instanteDesconexion = 0;
static int ultimoPorcentajeOTA = -1;

// Los comandos de la app se encolan y los aplica el loop (no se toca la tira desde el BLE)
#define LARGO_COMANDO 256
static QueueHandle_t colaComandos = NULL;

static void enviarEstadoOTA(const char* txt) {
  if (pOtaControl == NULL) return;
  pOtaControl->setValue((uint8_t*)txt, strlen(txt));
  if (conectado) pOtaControl->notify();
}

static volatile bool ajustarEnlace = false;

// Se aceptan varias conexiones a la vez (tu app + invitados): después de cada conexión se vuelve a anunciar
class CallbacksServidor : public BLEServerCallbacks {
  void onConnect(BLEServer* s, ble_gap_conn_desc* d) override {
    conexiones = conexiones + 1;
    ajustarEnlace = true;
    if (!estaActualizandoOTA() && pOtaControl) pOtaControl->setValue((uint8_t*)"IDLE", 4);
    if (conexiones < MAX_CONEXIONES) { instanteDesconexion = millis(); reanunciar = true; }
  }
  void onDisconnect(BLEServer* s, ble_gap_conn_desc* d) override {
    if (conexiones > 0) conexiones = conexiones - 1;
    if (estaActualizandoOTA() && d && d->conn_handle == conexionOTA) cancelarActualizacionOTA();
    instanteDesconexion = millis();
    reanunciar = true;
  }
};

class CallbacksConfig : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    uint8_t* d = c->getData();
    size_t n = c->getLength();
    if (d == NULL || n == 0 || colaComandos == NULL) return;
    char cmd[LARGO_COMANDO];
    if (n > LARGO_COMANDO - 1) n = LARGO_COMANDO - 1;
    memcpy(cmd, d, n);
    cmd[n] = '\0';
    xQueueSend(colaComandos, cmd, 0);
  }
};

class CallbacksBoton : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    uint8_t* d = c->getData();
    size_t n = c->getLength();
    for (size_t i = 0; d && i < n && colaBotones; i++) { char b = (char)d[i]; xQueueSend(colaBotones, &b, 0); }
  }
};

class CallbacksDibujo : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    uint8_t* d = c->getData();
    size_t n = c->getLength();
    if (!d || !n || !colaDibujo) return;
    static PaqueteDibujo p;
    p.n = n > sizeof(p.d) ? sizeof(p.d) : n;
    memcpy(p.d, d, p.n);
    xQueueSend(colaDibujo, &p, 0);
  }
};

class CallbacksOtaControl : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c, ble_gap_conn_desc* d) override {
    if (d) conexionOTA = d->conn_handle;
    onWrite(c);
  }
  void onWrite(BLECharacteristic* c) override {
    uint8_t* d = c->getData();
    size_t n = c->getLength();
    if (d == NULL || n == 0) return;
    char cmd[32];
    if (n > sizeof(cmd) - 1) n = sizeof(cmd) - 1;
    memcpy(cmd, d, n);
    cmd[n] = '\0';

    if (strncmp(cmd, "OPENZ:", 6) == 0) {   // OPENZ:comprimido:final
      ultimoPorcentajeOTA = 0;
      size_t comp = (size_t)atol(cmd + 6); const char* sep = strchr(cmd + 6, ':');
      size_t tot = sep ? (size_t)atol(sep + 1) : 0;
      enviarEstadoOTA(comp && tot && iniciarActualizacionOTAZ(tot, comp) ? "READY" : "ERR_BEGIN");
    } else if (strncmp(cmd, "OPEN:", 5) == 0) {
      ultimoPorcentajeOTA = 0;
      enviarEstadoOTA(iniciarActualizacionOTA((size_t)atol(cmd + 5)) ? "READY" : "ERR_BEGIN");
    } else if (strncmp(cmd, "DONE", 4) == 0) {
      enviarEstadoOTA(finalizarActualizacionOTA() ? "OK" : "ERR_END");
    } else if (strncmp(cmd, "ABORT", 5) == 0) {
      cancelarActualizacionOTA();
      enviarEstadoOTA("ABORTED");
    }
  }
};

class CallbacksOtaDatos : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    if (!escribirBloqueOTA(c->getData(), c->getLength())) {
      enviarEstadoOTA("ERR_WRITE");
      return;
    }
    int p = obtenerProgresoOTA();
    if (p - ultimoPorcentajeOTA >= 10 || p == 100) {
      ultimoPorcentajeOTA = p;
      char buf[16];
      snprintf(buf, sizeof(buf), "PROG:%d", p);
      enviarEstadoOTA(buf);
    }
  }
};

void iniciarBLE() {
  colaComandos = xQueueCreate(8, LARGO_COMANDO);
  colaBotones = xQueueCreate(16, sizeof(char));
  colaDibujo = xQueueCreate(6, sizeof(PaqueteDibujo));

  BLEDevice::init("Matriz LED");
  BLEDevice::setMTU(517);

  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new CallbacksServidor());

  BLEService* s = pServer->createService(BLEUUID(SERVICIO_UUID), 40);

  pConfig = s->createCharacteristic(CAR_CONFIG_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_NOTIFY);
  pConfig->addDescriptor(new BLE2902());
  pConfig->setCallbacks(new CallbacksConfig());

  pModos = s->createCharacteristic(CAR_MODOS_UUID, BLECharacteristic::PROPERTY_READ);

  pOtaVersion = s->createCharacteristic(CAR_OTA_VERSION_UUID, BLECharacteristic::PROPERTY_READ);

  pOtaControl = s->createCharacteristic(CAR_OTA_CONTROL_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_NOTIFY);
  pOtaControl->addDescriptor(new BLE2902());
  pOtaControl->setCallbacks(new CallbacksOtaControl());

  pOtaDatos = s->createCharacteristic(CAR_OTA_DATOS_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  pOtaDatos->setCallbacks(new CallbacksOtaDatos());

  pTelemetria = s->createCharacteristic(CAR_TELEMETRIA_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  pTelemetria->addDescriptor(new BLE2902());

  pMic = s->createCharacteristic(CAR_MIC_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  pMic->addDescriptor(new BLE2902());

  pBoton = s->createCharacteristic(CAR_BOTON_UUID, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  pBoton->setCallbacks(new CallbacksBoton());

  pDibujo = s->createCharacteristic(CAR_DIBUJO_UUID, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  pDibujo->setCallbacks(new CallbacksDibujo());

  pPantalla = s->createCharacteristic(CAR_PANTALLA_UUID, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  pPantalla->addDescriptor(new BLE2902());

  s->start();

  String txt = estadoComoTexto();
  pConfig->setValue((uint8_t*)txt.c_str(), txt.length());
  pModos->setValue((uint8_t*)LISTA_MODOS, strlen(LISTA_MODOS));
  pOtaVersion->setValue((uint8_t*)VERSION_FIRMWARE, strlen(VERSION_FIRMWARE));
  pOtaControl->setValue((uint8_t*)"IDLE", 4);

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICIO_UUID);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
}

void notificarEstadoBLE() {
  if (pConfig == NULL) return;
  String txt = estadoComoTexto();
  pConfig->setValue((uint8_t*)txt.c_str(), txt.length());
  if (conectado) pConfig->notify();
}

void manejarBLE() {
  // Comandos de la app
  char cmd[LARGO_COMANDO];
  bool hubo = false;
  while (colaComandos && xQueueReceive(colaComandos, cmd, 0) == pdTRUE) {
    pedirCambio(cmd);
    hubo = true;
  }
  if (hubo) notificarEstadoBLE();   // la app recibe lo que quedó aplicado

  // Botones del gamepad
  char b;
  while (colaBotones && xQueueReceive(colaBotones, &b, 0) == pdTRUE) if (!invitadoJugando()) panelBoton(b);   // si juega un invitado, el pad de tu app no interfiere

  // Dibujo desde la app (si un invitado estaba mostrando algo, vuelve lo tuyo primero)
  static PaqueteDibujo pd;
  while (colaDibujo && xQueueReceive(colaDibujo, &pd, 0) == pdTRUE) { invitadosDuenoToca(); panelDibujo(pd.d, pd.n); }

  // Volver a anunciarse después de que el celular se desconecta
  if (reanunciar && millis() - instanteDesconexion > 500) {
    reanunciar = false;
    if (conexiones < MAX_CONEXIONES && !estaActualizandoOTA()) BLEDevice::startAdvertising();
  }
  // Enlace rápido: radio a 2 Mbit/s y paquetes largos (251 bytes) -> OTA varias veces más rápida
  if (ajustarEnlace && conectado) {
    ajustarEnlace = false;
#ifdef CON_NIMBLE
    uint16_t id = pServer->getConnId();
    ble_gap_set_prefered_le_phy(id, BLE_GAP_LE_PHY_2M_MASK, BLE_GAP_LE_PHY_2M_MASK, 0);
    ble_gap_set_data_len(id, 251, 2120);
#endif
  }
  manejarReinicioOTA();
}

bool bleConectado() { return conectado; }
int  bleConexiones() { return conexiones; }

void enviarTelemetriaBLE(const char* txt) {
  if (pTelemetria == NULL || estaActualizandoOTA()) return;
  pTelemetria->setValue((uint8_t*)txt, strlen(txt));
  if (conectado) pTelemetria->notify();
}

void enviarMicBLE(const char* txt) {
  if (pMic == NULL || estaActualizandoOTA()) return;
  pMic->setValue((uint8_t*)txt, strlen(txt));
  if (conectado) pMic->notify();
}

void enviarPantallaBLE(const uint8_t* d, size_t n) {
  if (pPantalla == NULL || estaActualizandoOTA() || !conectado) return;
  pPantalla->setValue((uint8_t*)d, n);
  pPantalla->notify();
}
