#pragma once
#include <Arduino.h>

// Motor del "panel": fiestas, mensajes, animaciones y juegos (portado del simulador web).
// Trabaja en coordenadas de pantalla: x = 0 a la izquierda, y = 0 ARRIBA.

#define PANEL_W 15
#define PANEL_H 20

enum { ESC_BASICO = 0, ESC_FIESTA, ESC_MENSAJE, ESC_ANIM, ESC_JUEGO, ESC_DIBUJO, ESC_RELOJ, ESC_PROYECTO };
#define FIESTA_PROPIA 8   // índice de "Mi fiesta" (lista armada en la app)

// Lo que elige la app (se guarda en la flash)
struct Escena {
  uint8_t tipo;    // ESC_*
  uint8_t fiesta;  // índice de fiesta
  uint8_t anim;    // índice de animación
  uint8_t juego;   // índice de juego
  uint8_t paleta;  // 0 = automática, 1.. = fija
  uint8_t musica;  // 1 = reacciona a la música (micrófono)
  uint8_t txtCol;  // 0 paleta, 1 dorado, 2 fuego, 3 color fijo (el color elegido)
  uint8_t txtFondo;// 0 negro, 1 estrellas, 2 plasma, 3 fuego, 4 aurora, 5 ecualizador
  uint8_t rotSeg;  // animaciones: cambia sola cada N segundos (0 = no)
  uint8_t txtModo; // 0 normal, 1 grande, 2 vertical (sube)
  uint8_t relojModo; // 0 reloj, 1 cuenta regresiva
};

extern Escena escena;
extern char   textoPanel[48];
extern char   listaPropia[240];   // "Mi fiesta": "a4.8|tHOLA|a10.6" (a = animación.segundos, t = texto)
extern char   textoCuenta[24];    // lo que pasa al terminar la cuenta regresiva
extern uint32_t cuentaObjetivo;   // hora local (segundos) a la que termina la cuenta
extern uint8_t  lienzo[PANEL_W * PANEL_H * 3];   // dibujo (x, y desde arriba)

void panelArrancar();                       // aplica la escena actual (reinicia lo que se ve)
void panelTick(unsigned long ahora, bool golpe, bool hayMic, const float* bandas, float velocidad, uint8_t r, uint8_t g, uint8_t b);
void panelBoton(char b);                    // 'U','D','L','R','A'
float panelPixel(int x, int y, uint8_t& r, uint8_t& g, uint8_t& b);    // color del pixel (x, y desde arriba)
float panelFactorMusica();                  // brillo extra que late con la música
void panelEstado(char* buf, size_t n);      // "es=;fi=;it=;gs=;pts=;rec=" para la app
void panelCargarRecords();
bool panelNecesitaMic();                    // hay algo en pantalla que escucha la música
bool panelCambioSolo();                     // la animación cambió sola (rotación): avisar a la app
void panelDibujo(const uint8_t* d, size_t n);   // 'F' cuadro entero, 'P' pixeles sueltos, 'C' borrar
bool panelDibujoCambio();                   // el dibujo cambió (para guardarlo)
void panelHora(uint32_t localSeg);          // la app manda la hora local
void panelListaPropia(const char* s);       // aplica "Mi fiesta"
int  panelVueltasTexto();          // vueltas completas del texto actual
void panelJuegoInfo(int& estadoJuego, int& puntos, int& record);   // 0 demo, 1 cuenta, 2 jugando, 3 fin
int  panelCantJuegos();
extern uint32_t rotacionMs;   // cada cuánto cambian solas las animaciones (ms, 0 = no)
// Editor (proyecto tipo video): llega por la característica de dibujo ('J' partes, 'K' listo)
void panelProyectoCargar(const uint8_t* d, size_t n);   // al arrancar (lo guardado)
const uint8_t* panelProyectoDatos(size_t& n);           // para guardarlo
bool panelProyectoNuevo();                              // llegó uno nuevo (hay que guardarlo)
void panelProyectoIr(uint32_t ms);                      // saltar a ese momento
void panelProyectoPausa(bool p);
uint32_t panelProyectoTiempo();
// Año Nuevo automático: avisos + cuenta regresiva + festejo, por encima de cualquier escena
bool panelAnioNuevoParam(const char* par, const char* val);   // ny, nya, nyf, nyp
bool panelAnioNuevoToma();    // últimos 30 s y festejo: se muestra aunque la matriz esté apagada
bool panelAnioNuevoAviso();   // hay un aviso pasando ("FALTAN 10 MINUTOS")
long panelAnioNuevoFalta();                                    // segundos hasta las 00:00 (-999999 = no sabe la hora)
