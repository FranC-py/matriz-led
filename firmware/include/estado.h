#pragma once
#include <Arduino.h>

// Configuración que maneja la app (se guarda en la flash y sobrevive a reinicios)
struct Estado {
  bool    on;       // tira prendida / apagada (corta la alimentación con el MOSFET)
  uint8_t brillo;   // 0..255
  uint8_t modo;     // índice en NOMBRES_MODOS
  uint8_t r, g, b;  // color elegido
  uint8_t vel;      // velocidad 1..10
  uint8_t autoOn;   // 1 = modo automático (va rotando los efectos)
  uint8_t autoSeg;  // segundos por efecto en automático
  uint8_t sens;     // sensibilidad del micrófono 1..100
};

extern Estado estado;
extern const char* VERSION_FIRMWARE;
extern const char* LISTA_MODOS;      // "Color|c;Respirar|cv;..." (nombre|usa: c=color v=velocidad m=micrófono)

String estadoComoTexto();            // "on=1;bri=80;modo=2;r=255;g=0;b=128;vel=5;auto=0;aseg=30;sens=5;tmr=0"
void   pedirCambio(const char* txt); // lo llama el BLE: se aplica en el loop
// Invitados (los usa invitados.cpp): muestran algo en la matriz guardando lo tuyo
void   invitadoMostrarTexto(const char* t);
void   invitadoJugar(int juego);
void   terminarInvitado();                    // vuelve lo que tenías
bool   invitadoActivo();
