#include "../../firmware/src/panel.cpp"
#include <map>
#include <set>
uint32_t RS = 12345; unsigned long fakeMs = 0;
// ---- búsqueda: ¿existe una secuencia de botones que sobreviva N cuadros? ----
template <class G> struct Buscador {
  std::set<long long> malos; int prof;
  long long clave(const G& g, int d);
  bool vive(const G& g0, int d, const std::vector<char>& opciones) {
    if (d == 0) return true;
    long long kk = clave(g0, d); if (malos.count(kk)) return false;
    for (char o : opciones) { G g = g0; uint32_t rs = RS; if (o) g.in(o); g.f(0); sparks.clear(); bool ok = !g.over && vive(g, d - 1, opciones); RS = rs; if (ok) return true; }
    malos.insert(kk); return false;
  }
  // elige el botón de este cuadro (0 = nada)
  char elegir(const G& g0, int d, const std::vector<char>& opciones) {
    malos.clear();
    for (char o : opciones) { G g = g0; uint32_t rs = RS; if (o) g.in(o); g.f(0); sparks.clear(); bool ok = !g.over && vive(g, d - 1, opciones); RS = rs; if (ok) return o; }
    return -1;   // no hay salida
  }
};
template <> long long Buscador<Flappy>::clave(const Flappy& g, int d) { return ((long long)d << 40) ^ ((long long)lroundf(g.y * 1000) << 20) ^ (lroundf(g.vy * 10000) & 0xFFFFF) ^ ((long long)g.t << 48); }
template <> long long Buscador<Dino>::clave(const Dino& g, int d) { return ((long long)d << 40) ^ ((long long)lroundf(g.y * 20) << 20) ^ (lroundf(g.vy * 50) & 0xFFFFF) ^ ((long long)lroundf(g.d*10) << 46); }
template <> long long Buscador<Carrera>::clave(const Carrera& g, int d) { return ((long long)d << 40) ^ ((long long)g.l << 20) ^ ((long long)lroundf(g.d*10) << 44); }

template <> long long Buscador<Invasores>::clave(const Invasores& g, int d) { return ((long long)d << 40) ^ ((long long)g.sx << 20) ^ ((long long)g.t << 46) ^ ((long long)g.hayB << 30) ^ (long long)g.al.size() << 32 ^ lroundf(g.byy*10); }
template <class G> void detalle(const G&) {}
template <> void detalle(const Invasores& g) { int my=0; for (auto& a : g.al) my=max(my,a.y); printf("    sx=%d aliens=%zu y_max=%d speed=%d bombas:", g.sx, g.al.size(), my, g.speed); for (auto& b : g.bombs) printf(" (%.0f,%.1f)", b.x, b.y); printf("\n"); }
template <> void detalle(const Flappy& g) { printf("    y=%.2f vy=%.2f t=%d pipes:", g.y, g.vy, g.t); for (auto& p : g.pp) printf(" [x=%.1f g=%d gp=%d]", p.x, p.g, p.gp); printf("\n"); }
template <class G> void probar(const char* nombre, G& base, std::vector<char> ops, int prof, int partidas, int maxCuadros) {
  int imposibles = 0; long tot = 0; int maxs = 0; std::vector<int> scores;
  for (int p = 0; p < partidas; p++) {
    RS = 1000 + p * 7919; G g = base; g.init(); int c = 0;
    while (!g.over && c < maxCuadros) {
      Buscador<G> b; char o = b.elegir(g, prof, ops);
      if (o == (char)-1) { imposibles++; printf("  %s partida %d: SIN SALIDA en cuadro %d (puntos %d)\n", nombre, p, c, g.score); detalle(g); break; }
      if (o) g.in(o); g.f(0); sparks.clear(); c++;
    }
    scores.push_back(g.score); tot += g.score; maxs = max(maxs, g.score);
  }
  printf("%s: %d partidas, sin salida %d, puntos promedio %.1f, max %d\n", nombre, partidas, imposibles, tot / (float)partidas, maxs);
}
int main(int argc, char** argv) {
  prepararTablas();
  int que = argc > 1 ? atoi(argv[1]) : -1;
  if (que < 0 || que == 4) { Flappy f; probar("Flappy", f, { 0, 'A' }, 45, 40, 6000); }
  if (que < 0 || que == 1) { Dino d; probar("Dino", d, { 0, 'A' }, 40, 40, 6000); }
  if (que == 6) { Invasores v; probar("Invasores", v, { 'A', 0, 'L', 'R' }, 14, 20, 4000); }
  if (que < 0 || que == 7) { Carrera c; probar("Carrera", c, { 0, 'L', 'R' }, 30, 40, 6000); }
}
