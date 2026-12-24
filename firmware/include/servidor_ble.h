#pragma once
#include <Arduino.h>

void iniciarBLE();
void manejarBLE();            // llamar seguido desde el loop
void notificarEstadoBLE();    // manda la configuración actual a la app
bool bleConectado();
int  bleConexiones();          // cuántos celulares hay conectados (tu app + invitados)
void enviarTelemetriaBLE(const char* txt);
void enviarMicBLE(const char* txt);         // diagnóstico del micrófono (espectro)   // corriente, modo activo y vista previa
void enviarPantallaBLE(const uint8_t* d, size_t n);   // vista en vivo de la matriz (RGB444)
