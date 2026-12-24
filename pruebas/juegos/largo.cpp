#include "../../firmware/src/panel.cpp"
uint32_t RS = 4242; unsigned long fakeMs = 0;
int main() { prepararTablas(); mkStars();
  const char* nom[10] = {"Tetris","Dino","Snake","Pong","Flappy","Breakout","Invasores","Carrera","Stacker","Simon"};
  for (int jg = 0; jg < 10; jg++) { Juego* g = JUEGOS[jg]; long frames = 0; int partidas = 0, maxs = 0; double tot = 0;
    for (int p = 0; p < 30; p++) { g->over = false; g->init(); int c = 0; while (!g->over && c < 20000) { g->ai(c); g->f(c); drawSparks(); c++; } frames += c; partidas++; tot += g->score; maxs = max(maxs, g->score); }
    printf("%-9s demo-bot: %d partidas, %.0f s promedio, puntos prom %.1f max %d\n", nom[jg], partidas, frames / (double)partidas / 18.0, tot / partidas, maxs); } }
