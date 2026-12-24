#pragma once
#include <Arduino.h>

// Actualización del firmware por Bluetooth (mismo esquema que VitaLink)
bool iniciarActualizacionOTA(size_t tamanoTotal);
bool iniciarActualizacionOTAZ(size_t tamanoTotal, size_t comprimido);   // firmware comprimido (deflate)
bool escribirBloqueOTA(uint8_t* datos, size_t longitud);
bool finalizarActualizacionOTA();
void cancelarActualizacionOTA();
int  obtenerProgresoOTA();
bool estaActualizandoOTA();
void manejarReinicioOTA();
