#pragma once
#include <Arduino.h>

// Invitados que juegan desde su celular (red WiFi propia + página + turnos)
void iniciarInvitados();
void manejarInvitados();                               // llamar seguido desde el loop
void invitadosConfig(uint8_t nivel, uint16_t turnoSeg); // nivel 0 = cerrado, 1 = juegos con turnos
void invitadosDuenoToca();                             // tocaste algo en la app: pausa a los invitados
void invitadosPasarTurno();
bool invitadoJugando();                                // hay un turno en curso (tus botones no interfieren)
void invitadosTelemetria(char* buf, size_t n);         // "gq=..;gt=..;gj=..;gn=.."
