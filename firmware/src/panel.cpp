// Motor del panel: port a C++ del "Simulador panel LED" (fiestas, mensajes, animaciones y juegos)
// Coordenadas de pantalla: x a la derecha, y hacia ABAJO (main.cpp las da vuelta al mostrar).
#include "panel.h"
#include <Preferences.h>
#include <vector>
#include <math.h>
#include <string.h>

Escena escena = { 0, 1, 4, 0, 0, 0, 0, 0 };
char textoPanel[48] = "MODO FIESTA ON";
char listaPropia[240] = "a10.8|tBARILOCHE 2026|a4.8|a12.6";
char textoCuenta[24] = "FELIZ 2027";
uint32_t cuentaObjetivo = 0;
uint8_t lienzo[PANEL_W * PANEL_H * 3];

static const int W = PANEL_W, H = PANEL_H, NP = PANEL_W * PANEL_H;
static const float CX = (W - 1) / 2.0f, CY = (H - 1) / 2.0f;
static const float PIf = 3.14159265f;

struct C3 { float r, g, b; };
static inline C3 c3(float r, float g, float b) { return { r, g, b }; }

static float R[NP], G[NP], B[NP];        // cuadro que se dibuja
static float OR_[NP], OG_[NP], OB_[NP];  // cuadro que se ve (con el fundido)
static float PR[NP], PG[NP], PB[NP];     // cuadro anterior (para el fundido)
static float LR[NP], LG[NP], LB[NP];     // cuadro del paso anterior (para interpolar entre pasos)
static float fraccion = 1;               // cuánto del cuadro nuevo se ve (0..1): suaviza el movimiento
static int xf = 0;
uint32_t rotacionMs = 0;   // animaciones: cambian solas cada tanto (0 = no). De 1 s a 10 h

static inline float rnd() { return (esp_random() & 0xFFFFFF) / 16777216.0f; }
static inline int iround(float v) { return v >= 0 ? (int)(v + 0.5f) : -(int)(-v + 0.5f); }
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

// ---------------- Matemática rápida ----------------
// El ESP32-C6 no tiene unidad de punto flotante: sinf/cosf/atan2f/hypotf/fmodf cuestan muchísimo.
// Se usan tablas: seno de 1024 puntos, y distancia y ángulo al centro de cada pixel.
static float SIN_T[1025];
static float DIST_T[PANEL_W * PANEL_H], ANG_T[PANEL_W * PANEL_H];
static uint8_t HUE_T[360][3];   // hsl(h, 100, 50)
static bool tablasListas = false;
static void prepararTablas() {
  if (tablasListas) return;
  for (int i = 0; i <= 1024; i++) SIN_T[i] = sinf(i * 6.28318531f / 1024);
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { DIST_T[y * W + x] = hypotf(x - CX, y - CY); ANG_T[y * W + x] = atan2f(y - CY, x - CX); }
  for (int h = 0; h < 360; h++) {
    float a = .5f; auto f = [&](float n) { float k = fmodf(n + h / 30.0f, 12); return .5f - a * fmaxf(-1, fminf(k - 3, fminf(9 - k, 1))); };
    HUE_T[h][0] = (uint8_t)(255 * f(0) + .5f); HUE_T[h][1] = (uint8_t)(255 * f(8) + .5f); HUE_T[h][2] = (uint8_t)(255 * f(4) + .5f);
  }
  tablasListas = true;
}
static inline float fsin(float x) {
  float t = x * (1024 / 6.28318531f);
  int i = (int)t; if (t < 0) i--;             // floor rápido
  float fr = t - i; i &= 1023;
  return SIN_T[i] + (SIN_T[i + 1] - SIN_T[i]) * fr;
}
static inline float fcos(float x) { return fsin(x + 1.57079633f); }
static inline float DIST_(int x, int y) { return DIST_T[y * W + x]; }
static inline float ANG_(int x, int y) { return ANG_T[y * W + x]; }
static inline float wrap360(float h) { int i = (int)h; if (h < 0) i--; float f = h - i; i %= 360; if (i < 0) i += 360; return i + f; }

static void clr() { memset(R, 0, sizeof(R)); memset(G, 0, sizeof(G)); memset(B, 0, sizeof(B)); }
static void fade(float k) { for (int i = 0; i < NP; i++) { R[i] *= k; G[i] *= k; B[i] *= k; } }
static void set(float xf_, float yf_, C3 c, float a = 1) {
  int x = iround(xf_), y = iround(yf_);
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  int i = y * W + x; R[i] = c.r * a; G[i] = c.g * a; B[i] = c.b * a;
}
static void add(float xf_, float yf_, C3 c, float a = 1) {
  int x = iround(xf_), y = iround(yf_);
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  int i = y * W + x;
  R[i] = fminf(255, R[i] + c.r * a); G[i] = fminf(255, G[i] + c.g * a); B[i] = fminf(255, B[i] + c.b * a);
}
static void splat(float x, float y, C3 c, float a = 1) {
  float x0 = floorf(x), y0 = floorf(y), fx = x - x0, fy = y - y0;
  add(x0, y0, c, a * (1 - fx) * (1 - fy)); add(x0 + 1, y0, c, a * fx * (1 - fy));
  add(x0, y0 + 1, c, a * (1 - fx) * fy);   add(x0 + 1, y0 + 1, c, a * fx * fy);
}
static C3 hsl(float h, float s, float l) {
  if (s >= 100) {   // camino rápido (tabla): con saturación 100, la luz escala lineal hacia negro o blanco
    int hi = (int)wrap360(h); if (hi > 359) hi = 359;
    const uint8_t* c = HUE_T[hi]; l = clampf(l, 0, 100);
    if (l <= 50) { float k = l / 50; return c3(c[0] * k, c[1] * k, c[2] * k); }
    float k = (l - 50) / 50; return c3(c[0] + (255 - c[0]) * k, c[1] + (255 - c[1]) * k, c[2] + (255 - c[2]) * k);
  }
  h = wrap360(h); s /= 100; l = clampf(l, 0, 100) / 100;
  float a = s * fminf(l, 1 - l);
  auto f = [&](float n) { float k = n + h / 30; if (k >= 12) k -= 12; return l - a * fmaxf(-1, fminf(k - 3, fminf(9 - k, 1))); };
  return c3(255 * f(0), 255 * f(8), 255 * f(4));
}

// ---------------- Paletas ----------------
static const uint8_t PAL_C[8][4][3] = {
  {{0,0,0},{0,0,0},{0,0,0},{0,0,0}},                                   // arcoíris (usa hsl)
  {{0,229,255},{180,76,255},{40,80,255},{255,59,212}},                 // neón
  {{30,80,255},{0,229,255},{200,240,255},{60,30,200}},                 // océano
  {{255,180,30},{170,40,255},{255,240,180},{120,0,80}},                // dorado
  {{220,220,255},{60,120,255},{60,255,170},{150,60,255}},              // luna
  {{255,200,40},{255,90,0},{255,40,60},{255,140,0}},                   // fuego
  {{70,120,255},{255,255,255},{255,200,0},{0,229,255}},                // promo
  {{255,40,40},{40,255,90},{255,0,255},{255,255,0}},                   // ácido
};
enum { P_ARCOIRIS, P_NEON, P_OCEANO, P_DORADO, P_LUNA, P_FUEGO, P_PROMO, P_ACIDO };
static int palCur = -1;   // -1 = arcoíris (hsl)
static C3 pc_(float h, float l = 50) {
  if (palCur < 1) return hsl(h, 100, l);
  float v = wrap360(h) / 360 * 4; int i = (int)v; float f = v - i;
  const uint8_t* a = PAL_C[palCur][i % 4]; const uint8_t* b = PAL_C[palCur][(i + 1) % 4];
  float m = fminf(2, l / 50);
  return c3(fminf(255, (a[0] + (b[0] - a[0]) * f) * m), fminf(255, (a[1] + (b[1] - a[1]) * f) * m), fminf(255, (a[2] + (b[2] - a[2]) * f) * m));
}

// ---------------- Mapas de bits ----------------
static void bmp(const char* const* rows, int n, int x0, int y0, char ch, C3 c) {
  for (int y = 0; y < n; y++) for (int x = 0; rows[y][x]; x++) if (rows[y][x] == ch) set(x0 + x, y0 + y, c);
}
static void ctr(int w, int h, int& x, int& y) { x = (W - w) / 2; y = (H - h) / 2; }

// ---------------- Letras ----------------
struct Glifo { char c; const char* f[7]; };
static const Glifo F7[] = {
  {'A',{".###.","#...#","#...#","#####","#...#","#...#","#...#"}},{'B',{"####.","#...#","#...#","####.","#...#","#...#","####."}},
  {'C',{".###.","#...#","#....","#....","#....","#...#",".###."}},{'D',{"####.","#...#","#...#","#...#","#...#","#...#","####."}},
  {'E',{"#####","#....","#....","####.","#....","#....","#####"}},{'F',{"#####","#....","#....","####.","#....","#....","#...."}},
  {'G',{".###.","#...#","#....","#.###","#...#","#...#",".####"}},{'H',{"#...#","#...#","#...#","#####","#...#","#...#","#...#"}},
  {'I',{".###.","..#..","..#..","..#..","..#..","..#..",".###."}},{'J',{"..###","...#.","...#.","...#.","...#.","#..#.",".##.."}},
  {'K',{"#...#","#..#.","#.#..","##...","#.#..","#..#.","#...#"}},{'L',{"#....","#....","#....","#....","#....","#....","#####"}},
  {'M',{"#...#","##.##","#.#.#","#.#.#","#...#","#...#","#...#"}},{'N',{"#...#","#...#","##..#","#.#.#","#..##","#...#","#...#"}},
  {'^',{".##.#","#...#","##..#","#.#.#","#..##","#...#","#...#"}},{'O',{".###.","#...#","#...#","#...#","#...#","#...#",".###."}},
  {'P',{"####.","#...#","#...#","####.","#....","#....","#...."}},{'Q',{".###.","#...#","#...#","#...#","#.#.#","#..#.",".##.#"}},
  {'R',{"####.","#...#","#...#","####.","#.#..","#..#.","#...#"}},{'S',{".####","#....","#....",".###.","....#","....#","####."}},
  {'T',{"#####","..#..","..#..","..#..","..#..","..#..","..#.."}},{'U',{"#...#","#...#","#...#","#...#","#...#","#...#",".###."}},
  {'V',{"#...#","#...#","#...#","#...#","#...#",".#.#.","..#.."}},{'W',{"#...#","#...#","#...#","#.#.#","#.#.#","#.#.#",".#.#."}},
  {'X',{"#...#","#...#",".#.#.","..#..",".#.#.","#...#","#...#"}},{'Y',{"#...#","#...#",".#.#.","..#..","..#..","..#..","..#.."}},
  {'Z',{"#####","....#","...#.","..#..",".#...","#....","#####"}},
  {'0',{".###.","#...#","#..##","#.#.#","##..#","#...#",".###."}},{'1',{"..#..",".##..","..#..","..#..","..#..","..#..",".###."}},
  {'2',{".###.","#...#","....#","...#.","..#..",".#...","#####"}},{'3',{"####.","....#","....#",".###.","....#","....#","####."}},
  {'4',{"...#.","..##.",".#.#.","#..#.","#####","...#.","...#."}},{'5',{"#####","#....","####.","....#","....#","#...#",".###."}},
  {'6',{".###.","#....","#....","####.","#...#","#...#",".###."}},{'7',{"#####","....#","...#.","..#..",".#...",".#...",".#..."}},
  {'8',{".###.","#...#","#...#",".###.","#...#","#...#",".###."}},{'9',{".###.","#...#","#...#",".####","....#","....#",".###."}},
  {' ',{"...","...","...","...","...","...","..."}},{'!',{"#","#","#","#","#",".","#"}},{'?',{".###.","#...#","....#","...#.","..#..",".....","..#.."}},
  {'.',{".",".",".",".",".",".","#"}},{':',{".",".","#",".","#",".","."}},{'-',{"...","...","...","###","...","...","..."}},
  {'+',{".....","..#..","..#..","#####","..#..","..#..","....."}},{')',{"#..",".#.","..#","..#","..#",".#.","#.."}},
  {'(',{"..#",".#.","#..","#..","#..",".#.","..#"}},{'*',{".##.##.","#######","#######",".#####.","..###..","...#...","......."}},
  {',',{"..","..","..","..","..",".#","#."}},{'/',{"....#","....#","...#.","..#..",".#...","#....","#...."}},
};
struct Glifo3 { char c; const char* f[5]; };
static const Glifo3 F3[] = {
  {'0',{"###","#.#","#.#","#.#","###"}},{'1',{".#.","##.",".#.",".#.","###"}},{'2',{"###","..#","###","#..","###"}},
  {'3',{"###","..#",".##","..#","###"}},{'4',{"#.#","#.#","###","..#","..#"}},{'5',{"###","#..","###","..#","###"}},
  {'6',{"###","#..","###","#.#","###"}},{'7',{"###","..#","..#",".#.",".#."}},{'8',{"###","#.#","###","#.#","###"}},
  {'9',{"###","#.#","###","..#","###"}},{'%',{"#.#","..#",".#.","#..","#.#"}},
};
static const Glifo* g7(char c) { for (auto& g : F7) if (g.c == c) return &g; return nullptr; }
static const Glifo3* g3(char c) { for (auto& g : F3) if (g.c == c) return &g; return nullptr; }

typedef std::vector<uint16_t> Cols;   // cada columna: bits (bit y = fila y)
static Cols textCols(const char* s) {
  Cols cols;
  for (const char* p = s; *p; p++) {
    const Glifo* g = g7(*p); if (!g) g = g7(' ');
    int w = strlen(g->f[0]);
    for (int x = 0; x < w; x++) { uint8_t m = 0; for (int y = 0; y < 7; y++) if (g->f[y][x] == '#') m |= 1 << y; cols.push_back(m); }
    cols.push_back(0);
  }
  return cols;
}
template <typename F> static int glyph7(char ch, int x0, int y0, int sc, F col) {
  const Glifo* g = g7(ch); if (!g) return 0;
  int w = strlen(g->f[0]);
  for (int y = 0; y < 7; y++) for (int x = 0; x < w; x++) if (g->f[y][x] == '#')
    for (int a = 0; a < sc; a++) for (int b = 0; b < sc; b++) set(x0 + x * sc + a, y0 + y * sc + b, col(x0 + x * sc + a, y0 + y * sc + b));
  return w * sc;
}
template <typename F> static int glyph3(char ch, int x0, int y0, F col) {
  const Glifo3* g = g3(ch); if (!g) return 0;
  for (int y = 0; y < 5; y++) for (int x = 0; x < 3; x++) if (g->f[y][x] == '#') set(x0 + x, y0 + y, col(x0 + x, y0 + y));
  return 3;
}
static int strW7(const char* s) { int w = 0; for (; *s; s++) { const Glifo* g = g7(*s); w += (g ? strlen(g->f[0]) : 3) + 1; } return w - 1; }
static int strW3(const char* s) { int w = 0; for (; *s; s++) w += 4; return w - 1; }
template <typename F> static void str7(const char* s, int x, int y, F col) { for (; *s; s++) x += glyph7(*s, x, y, 1, col) + 1; }
template <typename F> static void str3(const char* s, int x, int y, F col) { for (; *s; s++) x += glyph3(*s, x, y, col) + 1; }
static C3 gold(float x, float y, float k) { float s = .55f + .45f * fsin((x + y) * .5f - k * .25f); return c3(255 * s, 180 * s, 30 * s); }

static float M[NP];
// Mezcla el texto (máscara M) sobre el fondo, con contorno oscuro para que se lea
template <typename F> static void blendMask(F colFn, bool outline, int si) {
  if (outline) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
    int i = y * W + x; if (M[i] > 0) continue; float m = 0;
    for (int dy = -1; dy < 2; dy++) for (int dx = -1; dx < 2; dx++) { int xx = x + dx, yy = y + dy; if (xx >= 0 && yy >= 0 && xx < W && yy < H) m = fmaxf(m, M[yy * W + xx]); }
    if (m > 0) { float f = 1 - .9f * m; R[i] *= f; G[i] *= f; B[i] *= f; }
  }
  for (int i = 0; i < NP; i++) if (M[i] > 0) {
    C3 c = colFn(i % W, i / W, si); float v = M[i];
    R[i] = R[i] * (1 - v) + c.r * v; G[i] = G[i] * (1 - v) + c.g * v; B[i] = B[i] * (1 - v) + c.b * v;
  }
}
template <typename F> static void drawScroll(const Cols& cols, float s, int y0, F colFn, bool outline, int rows = 7) {
  memset(M, 0, sizeof(M));
  int L = cols.size() + W;
  float ss = fmodf(fmodf(s, L) + L, L); int si = (int)floorf(ss); float fr = ss - si;
  for (int x = 0; x < W; x++) {
    int ia = ((x + si) % L) - W, ib = ((x + si + 1) % L) - W;
    uint16_t a = ia >= 0 && ia < (int)cols.size() ? cols[ia] : 0, b = ib >= 0 && ib < (int)cols.size() ? cols[ib] : 0;
    for (int y = 0; y < rows; y++) {
      float v = ((a >> y) & 1 ? 1 - fr : 0) + ((b >> y) & 1 ? fr : 0);
      if (v > 0 && y0 + y < H && y0 + y >= 0) M[(y0 + y) * W + x] = v;
    }
  }
  blendMask(colFn, outline, si);
}
// Letras al doble de tamaño (14 filas)
static Cols agrandar(const Cols& c) {
  Cols o; o.reserve(c.size() * 2);
  for (uint16_t m : c) { uint16_t d = 0; for (int y = 0; y < 7; y++) if ((m >> y) & 1) d |= 3 << (2 * y); o.push_back(d); o.push_back(d); }
  return o;
}
// Texto vertical: las letras una abajo de la otra, subiendo
template <typename F> static void drawVertical(const char* txt, float s, F colFn, bool outline) {
  memset(M, 0, sizeof(M));
  int n = strlen(txt), L = n * 9 + H;
  float ss = fmodf(fmodf(s, L) + L, L); int si = (int)floorf(ss); float fr = ss - si;
  for (int i = 0; i < n; i++) {
    const Glifo* g = g7(txt[i]); if (!g) continue; int w = strlen(g->f[0]), x0 = (W - w) / 2;
    for (int part = 0; part < 2; part++) {
      int top = H + i * 9 - si - part; float v = part ? fr : 1 - fr;
      for (int y = 0; y < 7; y++) for (int x = 0; x < w; x++) if (g->f[y][x] == '#') {
        int yy = top + y; if (yy >= 0 && yy < H) M[yy * W + x0 + x] = fmaxf(M[yy * W + x0 + x], v);
      }
    }
  }
  blendMask(colFn, outline, si);
}

// ---------------- Música ----------------
static bool musicOn = false, beat = false;
static float phase = 0;
static const float* bandasMic = nullptr;

// ---------------- Dibujos ----------------
static const char* INV[2][8] = {
  {"..#.....#..","...#...#...","..#######..",".##.###.##.","###########","#.#######.#","#.#.....#.#","...##.##..."},
  {"..#.....#..","#..#...#..#","#.#######.#","###.###.###","###########",".#########.","..#.....#..",".#.......#."}};
static const char* HB[8] = {".##....##.","####..####","##########","##########",".########.","..######..","...####...","....##...."};
static const char* HS[8] = {"..........","..##..##..",".########.",".########.","..######..","...####...","....##....",".........."};
static const char* MASK[8] = {"...............",".###.......###.","#####.....#####","##..##...##..##","##..#######..##",".#############.","..#####.#####..","...###...###..."};
static const char* CAP[8] = {".......#.......",".....#####.....","...#########...",".#############.","...#########...",".....#####.....","....#######....","....#######...."};

static int STX[15], STY[15], NST = 15;
static void mkStars() { uint32_t s = 7; NST = (int)roundf(NP / 20.0f); for (int i = 0; i < NST; i++) { s = (uint64_t)s * 16807 % 2147483647; STX[i] = s % W; s = (uint64_t)s * 16807 % 2147483647; STY[i] = s % H; } }
static void stars(float k, C3 c, float a0, float a1) { for (int i = 0; i < NST; i++) set(STX[i], STY[i], c, a0 + a1 * fabsf(fsin(k * .05f + i))); }
static int mountain(float x) { return iround(H * .58f + H * .14f * fsin(x * .5f) + H * .08f * fsin(x * 1.3f + 1)); }

struct Part { float x, y, vx, vy, l; C3 c; float s; };

// ================= Animaciones =================
enum {
  A_FUEGO, A_AURORA, A_NEVADA, A_MATRIX, A_PLASMA, A_LAVA, A_VORTICE, A_CALEIDO, A_GOTAS, A_ESTRELLAS,
  A_FUEGOS, A_CONFETI, A_PULSO, A_CORAZON, A_ECUALIZADOR, A_ONDAS, A_LUNA, A_ADN, A_VIDA, A_OJOS,
  A_EMOJI, A_GLITCH, A_PACMAN, A_CUENTA, A_CARGA, A_MASCARA, A_INVASORES, A_MOLINO, A_DISCO, A_ARCOIRIS,
  A_BIRRETE, A_ESPECTRO, A_BOMBO, A_ESPEJO, A_LLUVIARITMO, CANT_ANIMS
};

static float fuegoH[NP];
static std::vector<Part> nevP, gotD, fwP, fwR, confP, pulR;
static float matY[W], matS[W];
struct Blob { float x, y, vx, vy, r; } lavaB[5];
struct Star3 { float x, y, z; } est[55];
static float eqH[W], eqP[W], eqT[W];
static uint8_t vidaG[NP]; static uint16_t vidaA[NP];
static std::vector<float> invB; static int invHit = 0;
static Cols cuentaC;

static void initAnim(int a) {
  switch (a) {
    case A_FUEGO: memset(fuegoH, 0, sizeof(fuegoH)); break;
    case A_NEVADA: nevP.clear(); break;
    case A_MATRIX: for (int i = 0; i < W; i++) { matY[i] = -rnd() * H; matS[i] = .2f + rnd() * .35f; } break;
    case A_LAVA: for (auto& b : lavaB) b = { 3 + rnd() * (W - 6), 3 + rnd() * (H - 6), (rnd() - .5f) * .15f, (rnd() - .5f) * .15f, 1.8f + rnd() * 1.2f }; break;
    case A_GOTAS: gotD.clear(); break;
    case A_ESTRELLAS: for (auto& s : est) s = { rnd() * 2 - 1, rnd() * 2 - 1, rnd() }; break;
    case A_FUEGOS: fwP.clear(); fwR.clear(); break;
    case A_CONFETI: confP.clear(); break;
    case A_PULSO: pulR.clear(); break;
    case A_ECUALIZADOR: for (int i = 0; i < W; i++) { eqH[i] = eqP[i] = eqT[i] = 0; } break;
    case A_VIDA: for (int i = 0; i < NP; i++) { vidaG[i] = rnd() < .35f; vidaA[i] = 0; } break;
    case A_INVASORES: invB.clear(); invHit = 0; break;
    case A_CUENTA: fwP.clear(); fwR.clear(); cuentaC = textCols("FELIZ 2027"); break;
    case A_BOMBO: fwP.clear(); break;
    case A_LLUVIARITMO: confP.clear(); break;
  }
}

static void animFuegos() {
  fade(.78f);
  if (rnd() < .05f && fwR.size() < 2) fwR.push_back({ 3 + rnd() * (W - 6), (float)(H - 1), 0, -(.35f + rnd() * .15f) * H / 16, 2 + rnd() * H * .35f, pc_(rnd() * 360, 55), 0 });
  for (size_t i = 0; i < fwR.size();) {
    Part& r = fwR[i]; r.y += r.vy; splat(r.x, r.y, c3(255, 220, 160));
    if (r.y <= r.l) {   // l = altura de explosión
      for (int j = 0; j < 30 && fwP.size() < 160; j++) { float a = rnd() * 6.28f, v = .15f + rnd() * .35f; fwP.push_back({ r.x, r.y, fcos(a) * v, fsin(a) * v, 1, r.c, 0 }); }
      fwR.erase(fwR.begin() + i);
    } else i++;
  }
  for (size_t i = 0; i < fwP.size();) {
    Part& p = fwP[i]; p.x += p.vx; p.y += p.vy; p.vy += .012f; p.vx *= .97f; p.l -= .025f;
    splat(p.x, p.y, p.c, p.l);
    if (p.l > 0) i++; else fwP.erase(fwP.begin() + i);
  }
}

static void animEmoji(float k, int e) {
  clr(); if (e < 0) e = (int)floorf(k / 50) % 4;
  C3 Y = c3(255, 200, 0), D = c3(40, 20, 0);
  float r = fminf(W, H) / 2 - .1f; int cx = iround(CX), cy = iround(CY);
  auto P = [&](int dx, int dy, C3 c) { set(cx + dx, cy + dy, c); };
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (DIST_(x, y) < r) set(x, y, Y);
  if (e == 2) { int q[8][2] = {{-3,-2},{-2,-2},{-3,-1},{-2,-1},{2,-2},{3,-2},{2,-1},{3,-1}}; for (auto& p : q) P(p[0], p[1], c3(255, 20, 60)); }
  else { if (e == 1) { P(-3, -1, D); P(-2, -1, D); P(-1, -1, D); } else { P(-2, -2, D); P(-2, -1, D); } P(2, -2, D); P(2, -1, D); }
  if (e == 3) { int m[4][2] = {{0,2},{-1,3},{1,3},{0,4}}; for (auto& p : m) P(p[0], p[1], D); }
  else { int m[7][2] = {{-3,2},{-2,3},{-1,3},{0,3},{1,3},{2,3},{3,2}}; for (auto& p : m) P(p[0], p[1], D); }
}

// Nivel de una banda (0..1): real si hay micrófono, si no una imitación con ritmo
static float banda(int i, float k) {
  if (bandasMic) return bandasMic[i < 0 ? 0 : (i > 14 ? 14 : i)];
  float ph = fmodf(k, 9) / 9;
  return clampf((i < 4 ? .75f : .45f) * expf(-ph * 3) + .25f * (.5f + .5f * fsin(k * .3f + i)), 0, 1);
}
static float nivelTotal(float k) { float s = 0; for (int i = 0; i < 15; i++) s += banda(i, k); return s / 15; }

static void anim(int a, float k) {
  switch (a) {
    case A_FUEGO: {
      float* h = fuegoH;
      for (int x = 0; x < W; x++) {
        for (int y = 0; y < H - 1; y++) {
          float b = h[(y + 1) * W + x], l = h[(y + 1) * W + max(0, x - 1)], r = h[(y + 1) * W + min(W - 1, x + 1)];
          h[y * W + x] = fmaxf(0, (b * 2 + l + r) / 4 - rnd() * .04f - .01f);
        }
        h[(H - 1) * W + x] = rnd() < .5f ? .75f + rnd() * .25f : h[(H - 1) * W + x] * .85f;
      }
      for (int i = 0; i < NP; i++) { float v = h[i] * 3; R[i] = fminf(1, v) * 255; G[i] = clampf(v - 1, 0, 1) * 215; B[i] = clampf(v - 2, 0, 1) * 150; }
    } break;
    case A_AURORA: {
      clr(); stars(k, c3(150, 150, 200), .2f, .4f);
      for (int x = 0; x < W; x++) {
        float c = H * .25f + H * .15f * fsin(x * .45f + k * .03f) + H * .09f * fsin(x * .9f - k * .05f), a2 = .55f + .45f * fsin(x * .7f + k * .08f), L = H * .4f;
        for (int y = 0; y < H; y++) { float d = y - c; if (d < -1.5f || d > L) continue; float v = d < 0 ? 1 + d / 1.5f : 1 - d / L;
          add(x, y, d < 1 ? c3(60, 255, 170) : d < L * .45f ? c3(40, 200, 220) : c3(150, 60, 255), v * a2); }
      }
    } break;
    case A_NEVADA: {
      clr(); stars(k, c3(150, 150, 200), .15f, .3f);
      for (int x = 0; x < W; x++) { int top = mountain(x); for (int y = top; y < H - 1; y++) set(x, y, y < top + 2 ? c3(210, 225, 255) : c3(35, 45, 85)); set(x, H - 1, hsl(205, 100, 25 + 15 * fsin(x * .8f + k * .15f))); }
      for (int y = 1; y < 3; y++) for (int x = W - 4; x < W - 2; x++) set(x, y, c3(255, 250, 220));
      if (rnd() < .7f && nevP.size() < 80) nevP.push_back({ rnd() * W, -1, 0, .06f + rnd() * .1f, 0, c3(0, 0, 0), 0 });
      for (size_t i = 0; i < nevP.size();) { Part& p = nevP[i]; p.y += p.vy; p.x += fsin(p.y * 1.3f) * .05f; splat(p.x, p.y, c3(255, 255, 255), .8f);
        if (p.y < mountain(iround(clampf(p.x, 0, W - 1)))) i++; else nevP.erase(nevP.begin() + i); }
    } break;
    case A_MATRIX: {
      fade(.8f);
      for (int x = 0; x < W; x++) { matY[x] += matS[x]; if (matY[x] > H + 2) { matY[x] = -rnd() * 8; matS[x] = .2f + rnd() * .35f; }
        set(x, floorf(matY[x]), c3(170, 255, 170)); set(x, floorf(matY[x]) - 1, c3(0, 200, 60)); }
    } break;
    case A_PLASMA:
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float v = fsin(x * .35f + k * .05f) + fsin(y * .3f - k * .04f) + fsin((x + y) * .25f + k * .03f) + fsin(DIST_(x, y) * .4f - k * .06f);
        set(x, y, pc_((v + 4) * 45 + k, 50));
      } break;
    case A_LAVA:
      for (auto& b : lavaB) { b.x += b.vx; b.y += b.vy; if (b.x < 2 || b.x > W - 3) b.vx *= -1; if (b.y < 2 || b.y > H - 3) b.vy *= -1; }
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float s = 0; for (auto& b : lavaB) s += b.r * b.r / ((x - b.x) * (x - b.x) + (y - b.y) * (y - b.y) + .5f);
        set(x, y, s > 1 ? hsl(10 + fminf(40, (s - 1) * 25), 100, 40 + fminf(20, (s - 1) * 12)) : s > .5f ? c3(150 * (s - .5f) * 2, 10, 40 * (s - .5f) * 2) : c3(8, 0, 18));
      } break;
    case A_VORTICE:
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float r = DIST_(x, y), an = ANG_(x, y), v = fsin(an * 3 + r * .9f - k * .15f);
        set(x, y, v > 0 ? pc_(an * 57.3f + r * 20 + k * 2, 12 + 42 * v) : c3(0, 0, 0));
      } break;
    case A_CALEIDO:
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float fx = fminf(x, W - 1 - x), fy = fminf(y, H - 1 - y); if (fx > fy) { float t = fx; fx = fy; fy = t; }
        float v = fsin(fx * .8f + k * .05f) + fsin(fy * 1.1f - k * .07f) + fsin((fx + fy) * .5f + k * .03f);
        set(x, y, pc_(v * 60 + k * 2, fmaxf(0, 8 + v * 18)));
      } break;
    case A_GOTAS: {
      clr(); if (rnd() < .08f && gotD.size() < 8) gotD.push_back({ rnd() * W, rnd() * H, 0, 0, 0, c3(0, 0, 0), 0 });
      for (size_t i = 0; i < gotD.size();) { gotD[i].l++; if (gotD[i].l < 55) i++; else gotD.erase(gotD.begin() + i); }
      C3 c = palCur >= 1 ? pc_(200, 50) : c3(40, 170, 255);
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float v = 0;
        for (auto& d : gotD) { float R0 = d.l * .25f, d2 = (x - d.x) * (x - d.x) + (y - d.y) * (y - d.y), lo = fmaxf(0, R0 - .8f), hi = R0 + .8f;
          if (d2 <= lo * lo || d2 >= hi * hi) continue; float dd = fabsf(sqrtf(d2) - R0); if (dd < .8f) v += (1 - dd / .8f) * (1 - d.l / 55); }
        if (v > 0) set(x, y, c3(c.r * v, c.g * v, fminf(255, c.b * v))); }
    } break;
    case A_ESTRELLAS:
      fade(.55f);
      for (auto& s : est) { s.z -= .013f; float sx = CX + s.x / s.z * W * .4f, sy = CY + s.y / s.z * H * .4f;
        if (s.z < .05f || sx < -1 || sx > W || sy < -1 || sy > H) { s = { rnd() * 2 - 1, rnd() * 2 - 1, 1 }; continue; }
        splat(sx, sy, c3(200, 220, 255), 1.2f * (1 - s.z)); }
      break;
    case A_FUEGOS: animFuegos(); break;
    case A_CONFETI:
      fade(.6f);
      if ((int)confP.size() < NP / 6) for (int i = 0; i < 2; i++) confP.push_back({ rnd() * W, -1, 0, .12f + rnd() * .18f, 0, pc_(rnd() * 360, 55), rnd() * 6 });
      for (size_t i = 0; i < confP.size();) { Part& p = confP[i]; p.y += p.vy; p.x += fsin(p.y + p.s) * .12f; splat(p.x, p.y, p.c);
        if (p.y < H + .5f) i++; else confP.erase(confP.begin() + i); }
      break;
    case A_PULSO: {
      clr(); if ((musicOn ? beat : ((int)k % 16 == 0)) && pulR.size() < 8) pulR.push_back({ 0, 0, 0, 0, 0, c3(0, 0, 0), 0 });
      float mx = fmaxf(W, H) * .75f;
      for (size_t i = 0; i < pulR.size();) { pulR[i].x += .35f; if (pulR[i].x < mx) i++; else pulR.erase(pulR.begin() + i); }
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float d = DIST_(x, y);
        for (auto& o : pulR) { float dd = fabsf(d - o.x); if (dd < .7f) add(x, y, pc_(o.x * 25 + k * 2, 55), (1 - dd / .7f) * (1 - o.x / mx)); } }
    } break;
    case A_CORAZON: {
      clr(); float ph = musicOn ? phase : fmodf(k, 16) / 16; bool big = ph < .2f || (ph > .35f && ph < .5f); int px, py; ctr(10, 8, px, py);
      bmp(big ? HB : HS, 8, px, py, '#', big ? c3(255, 30, 70) : c3(190, 15, 50));
      if (big) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float d = DIST_(x, y); if (d > 6 && d < 7) add(x, y, c3(255, 30, 70), .15f); }
    } break;
    case A_ECUALIZADOR: {
      // Mejora: con la música activada usa las bandas reales del micrófono
      bool real = musicOn && bandasMic;
      if (real) for (int x = 0; x < W; x++) eqT[x] = fminf(H, bandasMic[x * 15 / W] * H);
      else if ((int)k % 3 == 0) for (int x = 0; x < W; x++) eqT[x] = fminf(H, (x < 4 ? .45f : .2f) * H + rnd() * (x < 4 ? .55f : .7f) * H);
      clr();
      for (int x = 0; x < W; x++) { eqH[x] += (eqT[x] - eqH[x]) * (real ? .6f : .35f); eqP[x] = fmaxf(eqP[x] - .15f, eqH[x]);
        for (int i = 0; i < iround(eqH[x]); i++) set(x, H - 1 - i, i > H * .72f ? c3(255, 40, 40) : i > H * .48f ? c3(255, 210, 0) : c3(40, 255, 90));
        set(x, H - 1 - iround(eqP[x]), c3(230, 230, 230)); }
    } break;
    case A_ONDAS:
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float v = fsin(DIST_(x, y) * 1.2f - k * .18f);
        set(x, y, v > 0 ? (palCur >= 1 ? pc_(k * 2 + v * 90, 10 + 42 * v) : hsl(225 + 40 * fsin(k * .01f + v), 100, 10 + 42 * v)) : c3(0, 0, 0)); }
      break;
    case A_LUNA: {
      clr(); stars(k, c3(200, 200, 255), .25f, .75f); float r = fminf(W, H) / 2 - 1.2f;
      const float cr[4][3] = {{-1.5f,-1.5f,1.5f},{2.5f,1.5f,1.2f},{-.5f,3.5f,1},{2.5f,-2.5f,.8f}};
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float d = DIST_(x, y);
        if (d < r) { float s = 1 - (x - CX + r) * .025f; for (auto& c : cr) { float ex = x - CX - c[0], ey = y - CY - c[1]; if (ex * ex + ey * ey < c[2] * c[2]) s *= .72f; } set(x, y, c3(240 * s, 228 * s, 190 * s)); }
        else if (d < r + 1.2f) set(x, y, c3(70, 66, 45), 1 - (d - r) / 1.2f); }
    } break;
    case A_ADN: {
      clr(); float am = W / 2.0f - 1.5f;
      for (int y = 0; y < H; y++) { float ph = y * .55f + k * .12f, s = fsin(ph), z = fcos(ph), x1 = CX + am * s, x2 = CX - am * s;
        if (y % 2 == 0) for (float x = fminf(x1, x2) + 1; x < fmaxf(x1, x2) - .5f; x++) add(x, y, c3(120, 120, 160), .35f);
        splat(x1, y, pc_(300, 55), .45f + .55f * (z > 0 ? 1 : .4f)); splat(x2, y, pc_(190, 55), .45f + .55f * (z > 0 ? .4f : 1)); }
    } break;
    case A_VIDA: {
      if ((int)k % 5 == 0) {
        static uint8_t n[NP]; int alive = 0, ch = 0;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int c = 0;
          for (int dy = -1; dy < 2; dy++) for (int dx = -1; dx < 2; dx++) if (dx || dy) c += vidaG[((y + dy + H) % H) * W + (x + dx + W) % W];
          int i = y * W + x; uint8_t v = (c == 3 || (c == 2 && vidaG[i])) ? 1 : 0; n[i] = v; alive += v; if (v != vidaG[i]) ch++; vidaA[i] = v ? vidaA[i] + 1 : 0; }
        memcpy(vidaG, n, NP);
        if (alive < 6 || ch < 2 || (int)k % 400 == 0) initAnim(A_VIDA);
      }
      clr(); for (int i = 0; i < NP; i++) if (vidaG[i]) set(i % W, i / W, pc_(160 + vidaA[i] * 14, 55));
    } break;
    case A_OJOS: {
      clr(); int dx = (int)clampf(iround(fsin(k * .04f) * 1.5f), -1, 1), dy = iround(fsin(k * .023f) * .8f); bool bl = fmodf(k, 70) < 3; int px, py; ctr(13, 6, px, py);
      static const char* OJO[6] = {".####.","######","######","######","######",".####."};
      for (int x0 : { px, px + 7 }) {
        if (bl) { for (int x = 0; x < 6; x++) set(x0 + x, py + 3, c3(240, 240, 240)); continue; }
        bmp(OJO, 6, x0, py, '#', c3(235, 235, 235));
        for (int a2 = 0; a2 < 2; a2++) for (int b2 = 0; b2 < 2; b2++) set(x0 + 2 + dx + a2, py + 2 + dy + b2, c3(20, 90, 255));
      }
    } break;
    case A_EMOJI: animEmoji(k, -1); break;
    case A_GLITCH: {
      if (rnd() < .07f) { for (int i = 0; i < NP; i++) { float v = rnd() * 200; R[i] = G[i] = B[i] = v; } return; }
      animEmoji(k, (int)floorf(k / 40) % 4);
      for (int y = 0; y < H; y++) { int sh = rnd() < .2f ? iround(rnd() * 4 - 2) : 0;
        if (sh) { float rr[W], gg[W], bb[W]; memcpy(rr, R + y * W, sizeof(rr)); memcpy(gg, G + y * W, sizeof(gg)); memcpy(bb, B + y * W, sizeof(bb));
          for (int x = 0; x < W; x++) { int s = min(W - 1, max(0, x - sh)); R[y * W + x] = rr[s]; G[y * W + x] = gg[s]; B[y * W + x] = bb[s]; } } }
      static float r2[NP]; memcpy(r2, R, sizeof(r2)); for (int i = 0; i < NP; i++) R[i] = r2[(i % W) < W - 1 ? i + 1 : i];
      if (rnd() < .3f) { int y = (int)floorf(rnd() * H); C3 c = hsl(rnd() * 360, 100, 50); for (int x = 0; x < W; x++) set(x, y, c); }
    } break;
    case A_PACMAN: {
      clr(); int y0 = iround(CY) - 2; float px = fmodf(k * .25f, W + 14) - 6; bool op = ((int)floorf(k / 3)) % 2;
      for (int x = 2; x < W; x += 3) if (x > px + 3) set(x, y0 + 2, c3(255, 190, 150));
      static const char* PA[5] = {".###.","####.","###..","####.",".###."}; static const char* PC[5] = {".###.","#####","#####","#####",".###."};
      bmp(op ? PA : PC, 5, iround(px), y0, '#', c3(255, 220, 0));
      static const char* GH[5] = {".###.","#####","#w#w#","#####","#.#.#"};
      bmp(GH, 5, iround(px) - 8, y0, '#', c3(255, 30, 30)); bmp(GH, 5, iround(px) - 8, y0, 'w', c3(255, 255, 255));
    } break;
    case A_CUENTA: {
      int kk = (int)k % 400, s = kk / 16;
      if (s < 10) {
        clr(); int n = 10 - s; C3 c = n <= 3 ? c3(255, 40, 40) : c3(255, 255, 255);
        float r = fmaxf(W, H) * .55f * (1 - (kk % 16) / 16.0f);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float dd = fabsf(DIST_(x, y) - r); if (dd < .6f) add(x, y, c, .35f * (1 - dd / .6f)); }
        auto col = [&](int, int) { return c; }; int px, py;
        if (n == 10) { ctr(11, 7, px, py); glyph7('1', px, py, 1, col); glyph7('0', px + 6, py, 1, col); }
        else { ctr(10, 14, px, py); glyph7('0' + n, px, py, 2, col); }
      } else { animFuegos(); drawScroll(cuentaC, (kk - 160) * .5f, (H - 7) / 2, [&](int x, int y, int) { return gold(x, y, kk); }, true); }
    } break;
    case A_CARGA: {
      clr(); int kk = (int)k % 170, p = min(99, (int)floorf(kk * .9f)); bool stuck = kk > 110; int yb = iround(CY) - 1;
      if (!(stuck && ((int)floorf(k / 6)) % 2)) { char s[12]; snprintf(s, sizeof(s), "%d%%", p); str3(s, (W - strW3(s)) / 2, yb - 7, [](int, int) { return c3(255, 255, 255); }); }
      for (int x = 0; x < W; x++) { set(x, yb, c3(200, 200, 200)); set(x, yb + 4, c3(200, 200, 200)); }
      for (int y = yb; y < yb + 5; y++) { set(0, y, c3(200, 200, 200)); set(W - 1, y, c3(200, 200, 200)); }
      int w = iround((W - 2) * p / 100.0f); for (int x = 1; x <= w; x++) for (int y = yb + 1; y < yb + 4; y++) set(x, y, stuck ? c3(255, 140, 0) : c3(40, 255, 90));
    } break;
    case A_MASCARA: {
      fade(.7f); int px, py; ctr(15, 8, px, py);
      if (rnd() < .6f) splat(rnd() * W, rnd() * py, c3(255, 255, 220));
      if (rnd() < .6f) splat(rnd() * W, py + 9 + rnd() * (H - py - 9), c3(255, 255, 220));
      for (int y = 0; y < 8; y++) for (int x = 0; MASK[y][x]; x++) if (MASK[y][x] == '#') { float s = .55f + .45f * fsin((px + x + py + y) * .6f - k * .2f); set(px + x, py + y, c3(255 * s, 175 * s, 30 * s)); }
      int q[4][2] = {{11,0},{12,-1},{13,-1},{12,0}}; for (auto& p : q) set(px + p[0], py + p[1], c3(170, 40, 255));
    } break;
    case A_INVASORES: {
      clr(); for (int i = 0; i < NST; i++) set(STX[i], STY[i], c3(80, 80, 120));
      int sw = (W - 11) / 2, ix = sw + iround(fsin(k * .05f) * sw), sx = iround(CX + fsin(k * .07f + 1) * (W / 2.0f - 2));
      bmp(INV[((int)floorf(k / 10)) % 2], 8, ix, 1, '#', invHit > 0 ? c3(255, 255, 255) : c3(40, 255, 90)); if (invHit > 0) invHit--;
      set(sx, H - 2, c3(0, 230, 255)); for (int x = -1; x < 2; x++) set(sx + x, H - 1, c3(0, 230, 255));
      if ((int)k % 18 == 0) { invB.push_back(sx); invB.push_back(H - 3); }
      for (size_t i = 0; i < invB.size();) { float& bx = invB[i]; float& by = invB[i + 1]; by -= .7f;
        if (by < 9 && bx >= ix && bx < ix + 11) { invHit = 5; invB.erase(invB.begin() + i, invB.begin() + i + 2); continue; }
        splat(bx, by, c3(255, 230, 0)); if (by > 0) i += 2; else invB.erase(invB.begin() + i, invB.begin() + i + 2); }
    } break;
    case A_MOLINO: {
      clr(); stars(k, c3(120, 120, 200), .3f, .7f); int hy = iround(H * .42f); float rr = fminf(W / 2.0f, H * .42f) - .3f;
      for (int y = hy + 1; y < H; y++) { float h = (y - hy) * .42f; for (int x = 0; x < W; x++) if (fabsf(x - CX) <= h + .3f) set(x, y, c3(25, 45, 150)); }
      set(floorf(CX), H - 4, c3(255, 190, 70)); set(ceilf(CX), H - 4, c3(255, 190, 70));
      float q = PIf / 2;
      static float mR[NP], mA[NP]; static bool mOk = false;
      if (!mOk) { for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { mR[y * W + x] = hypotf(x - CX, y - hy); mA[y * W + x] = atan2f(y - hy, x - CX); } mOk = true; }
      float giro = k * .06f; int vueltas = (int)(giro / q) + 1;
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float r = mR[y * W + x];
        if (r < 1) set(x, y, c3(255, 255, 255));
        else if (r < rr) { float an = mA[y * W + x] - giro + vueltas * q * 4; float m = an - (int)(an / q) * q; if (m < .3f) set(x, y, c3(90 + r * 15, 150 + r * 10, 255)); } }
    } break;
    case A_DISCO: {
      fade(.85f); float cy = CY - 1, r = fminf(W, H) / 2 - 2;
      for (int i = 0; i < 2; i++) { float x = rnd() * W, y = rnd() * H; if (hypotf(x - CX, y - cy) > r + 1) splat(x, y, pc_(rnd() * 360, 60)); }
      for (int y = 0; y < cy - r; y++) set(iround(CX), y, c3(110, 110, 110));
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if ((x - CX) * (x - CX) + (y - cy) * (y - cy) < r * r) { int v = ((int)floorf(x + k * .15f) + y) % 2 ? 150 : 90; set(x, y, rnd() < .06f ? c3(255, 255, 255) : c3(v, v, v + 50)); }
    } break;
    case A_ARCOIRIS: for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) set(x, y, pc_((x + y) * 12 + k * 4, 50)); break;
    case A_ESPECTRO: {   // espectro circular: cada ángulo es una frecuencia
      fade(.5f);
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float r = DIST_(x, y), an = ANG_(x, y) + PIf;   // 0..2π
        int b = (int)(an / (2 * PIf) * 15) % 15; float v = banda(b < 8 ? b : 14 - b, k);   // simétrico
        float lim = 1.5f + v * 8.5f;
        if (r < lim) set(x, y, pc_(b * 24 + k * 2, 30 + 25 * (1 - r / (lim + .01f))));
        else if (r < lim + 1) add(x, y, pc_(b * 24 + k * 2, 45), .35f);
      }
    } break;
    case A_BOMBO: {      // explosión de partículas en cada golpe
      fade(.75f);
      float bajo = (banda(0, k) + banda(1, k) + banda(2, k)) / 3;
      bool golpe = bandasMic ? beat : ((int)k % 9 == 0);
      if (golpe) { C3 c = pc_(k * 7, 55); for (int j = 0; j < 36 && fwP.size() < 160; j++) { float an = rnd() * 6.28f, v = .25f + rnd() * .55f; fwP.push_back({ CX, CY, fcos(an) * v, fsin(an) * v, 1, c, 0 }); } }
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float d = DIST_(x, y); if (d < 1 + bajo * 4) add(x, y, pc_(k * 7 + 180, 50), .6f * (1 - d / (1.01f + bajo * 4))); }
      for (size_t i = 0; i < fwP.size();) { Part& p = fwP[i]; p.x += p.vx; p.y += p.vy; p.vx *= .96f; p.vy *= .96f; p.l -= .03f; splat(p.x, p.y, p.c, p.l); if (p.l > 0) i++; else fwP.erase(fwP.begin() + i); }
    } break;
    case A_ESPEJO: {     // barras espejadas: cada fila es una frecuencia, crece desde el centro
      clr();
      for (int y = 0; y < H; y++) {
        int b = 14 - (y * 15 / H); float v = banda(b, k); int w = iround(v * (W / 2.0f));
        for (int i = 0; i <= w; i++) { float a2 = 1 - .5f * i / (W / 2.0f); C3 c = pc_(b * 24 + k * 1.5f, 50); set(CX + i, y, c, a2); set(CX - i, y, c, a2); }
      }
    } break;
    case A_LLUVIARITMO: {   // la lluvia se vuelve tormenta cuando sube la música
      fade(.7f); float lv = nivelTotal(k);
      int nuevas = (int)(lv * 4) + (rnd() < lv * 2 ? 1 : 0);
      for (int j = 0; j < nuevas && confP.size() < 120; j++) { int b = (int)(rnd() * 15); confP.push_back({ rnd() * W, -1, 0, .25f + banda(b, k) * .8f, 0, pc_(b * 24 + k, 55), 0 }); }
      for (size_t i = 0; i < confP.size();) { Part& p = confP[i]; p.y += p.vy; splat(p.x, p.y, p.c); if (p.y < H + .5f) i++; else confP.erase(confP.begin() + i); }
    } break;
    case A_BIRRETE: {
      fade(.85f); if (rnd() < .4f) splat(rnd() * W, rnd() * H, pc_(rnd() * 360, 55));
      int px, py; ctr(15, 9, px, py); bmp(CAP, 8, px, py, '#', c3(70, 120, 255));
      int tx = px + 12 + iround(fsin(k * .1f)); for (int y = 3; y < 8; y++) set(y < 5 ? px + 12 : tx, py + y, c3(255, 200, 0)); set(tx, py + 8, c3(255, 200, 0));
    } break;
  }
}

// ================= Juegos =================
static std::vector<Part> sparks;
static void burst(float x, float y, C3 c, int n = 8) { for (int i = 0; i < n && sparks.size() < 120; i++) { float a = rnd() * 6.28f, v = .1f + rnd() * .3f; sparks.push_back({ x, y, fcos(a) * v, fsin(a) * v, 1, c, 0 }); } }
static void drawSparks() { for (size_t i = 0; i < sparks.size();) { Part& p = sparks[i]; p.x += p.vx; p.y += p.vy; p.vy += .02f; p.l -= .07f; splat(p.x, p.y, p.c, p.l); if (p.l > 0) i++; else sparks.erase(sparks.begin() + i); } }
static const C3 ROWC[5] = { {255,50,50},{255,150,0},{255,230,0},{40,220,80},{0,229,255} };

struct Juego {
  int score = 0; bool over = false;
  virtual void init() = 0; virtual void in(char b) = 0; virtual void ai(int k) {} virtual void f(int k) = 0;
  virtual ~Juego() {}
};

// Colores: utilidades para los juegos
static inline C3 mulc(C3 a, float k) { return c3(a.r * k, a.g * k, a.b * k); }
static inline C3 mixc(C3 a, C3 b, float t) { return c3(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t); }
static void cielo(C3 arriba, C3 abajo, int y0, int y1) { for (int y = y0; y < y1; y++) { C3 c = mixc(arriba, abajo, (y - y0) / (float)max(1, y1 - y0 - 1)); for (int x = 0; x < W; x++) set(x, y, c); } }
static void puntaje(int s, C3 c, float a = .55f) { char t[12]; snprintf(t, sizeof(t), "%d", s); str3(t, W - strW3(t), 0, [&](int, int) { return mulc(c, a); }); }

// ---- Tetris ----
static const int8_t TP[7][4][2] = {{{0,1},{1,1},{2,1},{3,1}},{{1,0},{2,0},{1,1},{2,1}},{{1,0},{0,1},{1,1},{2,1}},{{1,0},{2,0},{0,1},{1,1}},{{0,0},{1,0},{1,1},{2,1}},{{0,0},{0,1},{1,1},{2,1}},{{2,0},{0,1},{1,1},{2,1}}};
static const C3 TC[7] = {{0,229,255},{255,212,0},{180,76,255},{40,255,90},{255,50,50},{47,107,255},{255,140,26}};
struct Tetris : Juego {
  int8_t b[H][10]; int p, r, x, y, next, lines, t, tt, bx; bool plan; int pr, px;
  int limpiando; bool fila[H]; int destello;
  void cells(int pp, int rr, int xx, int yy, int out[4][2]) {
    int c[4][2]; for (int i = 0; i < 4; i++) { c[i][0] = TP[pp][i][0]; c[i][1] = TP[pp][i][1]; }
    for (int n = 0; n < ((rr % 4) + 4) % 4; n++) for (int i = 0; i < 4; i++) { int q0 = c[i][0], q1 = c[i][1];
      if (pp == 0) { c[i][0] = 3 - q1; c[i][1] = q0; } else if (pp == 1) {} else { c[i][0] = 2 - q1; c[i][1] = q0; } }
    for (int i = 0; i < 4; i++) { out[i][0] = c[i][0] + xx; out[i][1] = c[i][1] + yy; }
  }
  bool fitsB(int pp, int rr, int xx, int yy, int8_t bb[H][10]) { int c[4][2]; cells(pp, rr, xx, yy, c);
    for (auto& q : c) if (!(q[0] >= 0 && q[0] < 10 && q[1] < H && (q[1] < 0 || bb[q[1]][q[0]] < 0))) return false; return true; }
  bool fits(int pp, int rr, int xx, int yy) { return fitsB(pp, rr, xx, yy, b); }
  void init() override { bx = W > 16 ? (W - 14) / 2 : 0; memset(b, -1, sizeof(b)); lines = 0; score = 0; t = 0; tt = 0; limpiando = 0; destello = 0; next = (int)(rnd() * 7); spawn(); }
  void spawn() { p = next; next = (int)(rnd() * 7); r = 0; x = 3; y = -1; plan = false; if (!fits(p, 0, 3, -1)) over = true; }
  void lock() {
    int c[4][2]; cells(p, r, x, y, c); for (auto& q : c) { if (q[1] >= 0) b[q[1]][q[0]] = p; else over = true; }
    int n = 0; for (int yy = 0; yy < H; yy++) { bool full = true; for (int xx = 0; xx < 10; xx++) if (b[yy][xx] < 0) full = false; fila[yy] = full; if (full) n++; }
    if (n && !over) { limpiando = 8; lines += n; static const int pts[5] = { 0, 1, 3, 5, 8 }; score += pts[n]; destello = 6 + n * 3;
      for (int yy = 0; yy < H; yy++) if (fila[yy]) for (int xx = 0; xx < 10; xx += 3) burst(bx + 1 + xx, yy, n >= 4 ? hsl(xx * 30.0f, 100, 60) : c3(255, 255, 255), 2); return; }
    if (!over) spawn();
  }
  void quitarFilas() { int8_t nb[H][10]; int ny = H - 1;
    for (int yy = H - 1; yy >= 0; yy--) if (!fila[yy]) { memcpy(nb[ny], b[yy], 10); ny--; }
    for (; ny >= 0; ny--) memset(nb[ny], -1, 10); memcpy(b, nb, sizeof(b)); spawn(); }
  void drop() { if (fits(p, r, x, y + 1)) y++; else lock(); }
  void in(char k) override {
    if (limpiando || over) return;
    if (k == 'L' && fits(p, r, x - 1, y)) x--;
    if (k == 'R' && fits(p, r, x + 1, y)) x++;
    if (k == 'U') { for (int dx : { 0, -1, 1, -2, 2 }) if (fits(p, r + 1, x + dx, y)) { r++; x += dx; break; } }
    if (k == 'D') { drop(); t = 0; }
    if (k == 'A') { while (fits(p, r, x, y + 1)) y++; lock(); }
  }
  void ai(int k) override {
    if (limpiando) return;
    if (!plan) { float best = -1e9; pr = r; px = x;
      for (int rr = 0; rr < 4; rr++) for (int xx = -2; xx < 10; xx++) { if (!fits(p, rr, xx, y)) continue; int yy = y; while (fits(p, rr, xx, yy + 1)) yy++;
        int8_t bb[H][10]; memcpy(bb, b, sizeof(b)); bool bad = false; int c[4][2]; cells(p, rr, xx, yy, c); for (auto& q : c) { if (q[1] < 0) bad = true; else bb[q[1]][q[0]] = 1; }
        if (bad) continue; int full = 0; for (int cy = 0; cy < H; cy++) { bool f = true; for (int cx = 0; cx < 10; cx++) if (bb[cy][cx] < 0) f = false; if (f) full++; }
        float h = 0, holes = 0, bump = 0; int prev = -1;
        for (int cx = 0; cx < 10; cx++) { int top = H; for (int cy = 0; cy < H; cy++) if (bb[cy][cx] >= 0) { top = cy; break; } int chh = H - top; h += chh;
          for (int cy = top + 1; cy < H; cy++) if (bb[cy][cx] < 0) holes++; if (prev >= 0) bump += abs(chh - prev); prev = chh; }
        float s = full * 8 - h * .5f - holes * 4 - bump * .35f; if (s > best) { best = s; pr = rr; px = xx; } }
      plan = true; }
    if (k % 2) return; int bx0 = x, br0 = r;
    if (((r % 4) + 4) % 4 != ((pr % 4) + 4) % 4) in('U'); else if (x < px) in('R'); else if (x > px) in('L'); else { in('D'); return; }
    if (x == bx0 && r == br0) in('D');
  }
  void f(int k) override {
    int o = bx; clr();
    // Paredes con brillo que late cuando hacés líneas
    float lw = destello > 0 ? 1 : .55f; if (destello > 0) destello--;
    for (int yy = 0; yy < H; yy++) { C3 wc = hsl(220 + yy * 3.0f, 70, 22 + 30 * (destello > 0 ? 1 : 0)); set(o, yy, wc, lw); set(o + 11, yy, wc, lw); }
    for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < 10; xx++) if (b[yy][xx] >= 0) {
      C3 c = TC[b[yy][xx]];
      if (limpiando && fila[yy]) c = (limpiando / 2) % 2 ? c3(255, 255, 255) : mixc(c, c3(255, 255, 255), .5f);
      set(o + xx + 1, yy, c, .9f); }
    if (limpiando) { if (--limpiando == 0) quitarFilas(); }
    else {
      t++; tt++; if (t >= max(3, 10 - lines / 4 - tt / 1080)) { t = 0; drop(); }
      int c[4][2];
      if (!over && !limpiando) {
        int gy = y; while (fits(p, r, x, gy + 1)) gy++;                    // sombra: dónde va a caer
        cells(p, r, x, gy, c); for (auto& q : c) if (q[1] >= 0) set(o + q[0] + 1, q[1], TC[p], .18f);
        cells(p, r, x, y, c); for (auto& q : c) set(o + q[0] + 1, q[1], TC[p]);
      }
    }
    int c[4][2]; cells(next, 1, o + 11, 1, c); for (auto& q : c) set(q[0], q[1], TC[next], .55f);   // la que viene
    int sw = W - o - 12; for (int i = 0; i < min(lines, sw * 8); i++) set(o + 12 + i % sw, H - 1 - i / sw, hsl(40 + i * 6.0f, 100, 50), .8f);
  }
};

// ---- Dino ----
static const char* DINO_A[5] = { "..##", "..#.", "####", ".##.", ".#.." };
static const char* DINO_B[5] = { "..##", "..#.", "####", ".##.", "...#" };
static const char* DINO_S[5] = { "..##", "..#.", "####", ".##.", ".#.#" };
struct Dino : Juego {
  float y, vy, sp, d, nx; int paso; struct Ob { float x; int h, w; }; std::vector<Ob> ob;
  static constexpr float SALTO = 1.0f, GRAV = .1f;
  void init() override { y = 0; vy = 0; ob.clear(); sp = .35f; d = 0; nx = 10; score = 0; paso = 0; }
  void in(char b) override { if ((b == 'U' || b == 'A') && y <= .01f) vy = SALTO; }
  void ai(int) override { for (auto& o : ob) if (o.x + o.w > 2) { if (o.x - 5.5f >= 0 && o.x - 5.5f < sp * 3) in('A'); break; } }
  void f(int k) override {
    int gy = H - 3;
    bool enAire = y > 0 || vy > 0;
    if (enAire) { y += vy; vy -= GRAV; if (y <= 0) { y = 0; vy = 0; burst(3.5f, gy - .5f, c3(150, 120, 90), 4); } }
    // Obstáculos: la distancia mínima siempre deja aterrizar y volver a saltar (no hay combinaciones imposibles)
    float aire = 2 * SALTO / GRAV;                                        // cuadros que dura un salto
    nx -= sp; if (nx <= 0) {
      int w = rnd() < .3f ? 3 : 1, h = 2 + (int)(rnd() * (d > 300 ? 3 : 2));
      ob.push_back({ (float)W, h, w });
      nx = sp * (aire + 6) + w + 3 + rnd() * (14 - fminf(8, d * .01f));
    }
    for (auto& o : ob) o.x -= sp; for (size_t i = 0; i < ob.size();) if (ob[i].x > -4) i++; else ob.erase(ob.begin() + i);
    d += sp; sp = fminf(.7f, .35f + d * .0012f); score = (int)(d / 3);
    int top = gy - 5 - iround(y);
    const char** dino = enAire ? DINO_S : ((paso++ / 3) % 2 ? DINO_A : DINO_B);
    for (auto& o : ob) for (int c = 0; c < o.w; c++) { int cx = iround(o.x) + c, alto = o.w == 3 && c != 1 ? o.h - 1 : o.h; for (int cy = gy - alto; cy < gy; cy++)
      for (int j = 0; j < 5; j++) for (int i = 0; i < 4; i++) if (dino[j][i] == '#' && 2 + i == cx && top + j == cy) over = true; }
    // Dibujo: cielo de noche con estrellas y luna, suelo que se mueve
    clr(); cielo(c3(5, 8, 30), c3(40, 20, 60), 0, gy);
    for (int i = 0; i < 6; i++) { int sx = ((i * 37 + 11) - (int)(d * .15f)) % (W + 4); if (sx < 0) sx += W + 4; set(sx - 2, 1 + (i * 5) % (gy - 6), c3(200, 200, 255), .3f + .3f * fabsf(fsin(k * .05f + i))); }
    int mx = W - 3 - (int)(d * .02f) % (W + 6); set(mx, 2, c3(240, 230, 180)); set(mx + 1, 2, c3(240, 230, 180)); set(mx, 3, c3(240, 230, 180)); set(mx + 1, 3, c3(200, 190, 150));
    for (int x = 0; x < W; x++) { int s = (x + (int)floorf(d)) ; set(x, gy, s % 4 ? c3(160, 120, 70) : c3(110, 80, 45)); for (int yy = gy + 1; yy < H; yy++) set(x, yy, (s * 7 + yy * 3) % 11 == 0 ? c3(70, 50, 30) : c3(40, 28, 18)); }
    for (auto& o : ob) {   // cactus con brazos
      for (int c = 0; c < o.w; c++) { int alto = o.w == 3 && c != 1 ? o.h - 1 : o.h; for (int cy = gy - alto; cy < gy; cy++) set(o.x + c, cy, c == 1 || o.w == 1 ? c3(50, 210, 80) : c3(30, 160, 60)); }
    }
    for (int j = 0; j < 5; j++) for (int i = 0; i < 4; i++) if (dino[j][i] == '#') set(2 + i, top + j, j < 2 ? c3(120, 255, 140) : c3(70, 220, 100));
    set(4, top, c3(10, 30, 10));   // ojo
    puntaje(score, c3(200, 200, 255));
  }
};

// ---- Snake ----
struct Snake : Juego {
  std::vector<std::pair<int, int>> s; int dx, dy, ndx, ndy, t, fx, fy, fl;
  bool wall(int x, int y) { return x < 1 || x > W - 2 || y < 1 || y > H - 2; }
  bool body(int x, int y, bool sinCola) { for (size_t i = 0; i < s.size() - (sinCola ? 1 : 0); i++) if (s[i].first == x && s[i].second == y) return true; return false; }
  void nf() { int libres = (W - 2) * (H - 2) - (int)s.size(); if (libres <= 0) { over = true; return; }
    do { fx = 1 + (int)(rnd() * (W - 2)); fy = 1 + (int)(rnd() * (H - 2)); } while (body(fx, fy, false)); }
  void init() override { int cy = iround(CY); s = { {4, cy}, {3, cy}, {2, cy} }; dx = 1; dy = 0; ndx = 1; ndy = 0; t = 0; score = 0; fl = 0; nf(); }
  void in(char b) override { int mx = 0, my = 0; if (b == 'L') mx = -1; else if (b == 'R') mx = 1; else if (b == 'U') my = -1; else if (b == 'D') my = 1; else return;
    if (!(mx == -dx && my == -dy)) { ndx = mx; ndy = my; } }
  void ai(int) override {
    int hx = s[0].first, hy = s[0].second; float bs = 1e9; int bx = 0, by = 0; bool ok = false;
    int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
    for (auto& m : dirs) { if (m[0] == -dx && m[1] == -dy) continue; int nx = hx + m[0], ny = hy + m[1]; if (wall(nx, ny) || body(nx, ny, true)) continue;
      int free = 0; for (auto& q : dirs) { int cx = nx + q[0], cy = ny + q[1]; if (!wall(cx, cy) && !body(cx, cy, false)) free++; }
      float sc = abs(nx - fx) + abs(ny - fy) + (free < 2 ? 6 : 0) + rnd() * .1f; if (sc < bs) { bs = sc; bx = m[0]; by = m[1]; ok = true; } }
    if (ok) { ndx = bx; ndy = by; }
  }
  void f(int k) override {
    // Velocidad: arranca tranqui (3,6 pasos por segundo) y llega a 9 por segundo
    t++; if (t >= max(2, 5 - score / 4)) { t = 0; dx = ndx; dy = ndy; int nx = s[0].first + dx, ny = s[0].second + dy;
      if (wall(nx, ny) || body(nx, ny, true)) { over = true; return; }
      s.insert(s.begin(), { nx, ny }); if (nx == fx && ny == fy) { score++; burst(nx, ny, c3(255, 80, 80), 10); nf(); fl = 6; } else s.pop_back(); }
    clr();
    for (int y = 1; y < H - 1; y++) for (int x = 1; x < W - 1; x++) if ((x + y) % 2) set(x, y, c3(8, 14, 10));   // cuadriculado suave
    C3 bc = fl > 0 ? mixc(c3(30, 40, 90), c3(80, 255, 120), fl / 6.0f) : c3(30, 40, 90); if (fl > 0) fl--;
    for (int x = 0; x < W; x++) { set(x, 0, bc); set(x, H - 1, bc); } for (int y = 0; y < H; y++) { set(0, y, bc); set(W - 1, y, bc); }
    float pul = .65f + .35f * fabsf(fsin(k * .25f));   // manzana que late con brillo alrededor
    for (int dy2 = -1; dy2 <= 1; dy2++) for (int dx2 = -1; dx2 <= 1; dx2++) if (dx2 || dy2) { int ax = fx + dx2, ay = fy + dy2; if (!wall(ax, ay)) add(ax, ay, c3(255, 30, 40), .12f * pul); }
    set(fx, fy, c3(255, 40, 60), pul);
    int n = s.size();
    for (int i = n - 1; i >= 0; i--) { float u = n > 1 ? i / (float)(n - 1) : 0;
      set(s[i].first, s[i].second, i ? hsl(140 + u * 60, 100, 50 - u * 22) : c3(220, 255, 200)); }
  }
};

// ---- Pong (vertical: vos abajo) ----
struct Pong : Juego {
  bool vert; int La, Lc; float p, c, ba, bc, va, vc; int cs, tt; float ta[4], tc4[4];
  void xy(float a, float cc, float& x, float& y) { if (vert) { x = cc; y = H - 1 - a; } else { x = a; y = cc; } }
  void serve(int d) { ba = La / 2.0f - .5f; bc = 2 + rnd() * (Lc - 4); va = .3f * d; vc = (rnd() - .5f) * .4f; for (int i = 0; i < 4; i++) { ta[i] = ba; tc4[i] = bc; } }
  void init() override { vert = H > W; La = vert ? H : W; Lc = vert ? W : H; p = Lc / 2 - 2; c = p; score = 0; cs = 0; tt = 0; serve(1); }
  void in(char b) override { int m = 0; if (vert) { if (b == 'L') m = -1; if (b == 'R') m = 1; } else { if (b == 'U') m = -1; if (b == 'D') m = 1; } if (m) p = clampf(p + m, 0, Lc - 4); }
  void ai(int k) override { if (k % 2) return; float t = bc - 1.5f; if (p < t - .6f) in(vert ? 'R' : 'D'); else if (p > t + .6f) in(vert ? 'L' : 'U'); }
  void f(int) override {
    for (int i = 3; i > 0; i--) { ta[i] = ta[i - 1]; tc4[i] = tc4[i - 1]; } ta[0] = ba; tc4[0] = bc;
    ba += va; bc += vc; if (bc < 0) { bc = 0; vc *= -1; } if (bc > Lc - 1) { bc = Lc - 1; vc *= -1; }
    tt++; float csp = fminf(.32f, .18f + tt * .00015f), tcc = clampf(bc - 1.5f, 0, Lc - 4); c += clampf(tcc - c, -csp, csp);
    // La pelota nunca va más rápido de lo que se puede alcanzar
    if (va < 0 && ba <= 1) { if (bc >= p - .6f && bc <= p + 3.6f) { ba = 1; va = fminf(.6f, -va * 1.08f); vc = clampf(vc + (bc - (p + 1.5f)) * .08f, -.45f, .45f); float qx, qy; xy(1, bc, qx, qy); burst(qx, qy, c3(0, 229, 255), 6); }
      else if (ba < 0) { cs++; if (cs >= 5) { over = true; return; } serve(1); } }
    if (va > 0 && ba >= La - 2) { int ci = iround(c); if (bc >= ci - .6f && bc <= ci + 3.6f) { ba = La - 2; va = -fminf(.6f, va * 1.08f); vc = clampf(vc + (bc - (ci + 1.5f)) * .08f, -.45f, .45f); float qx, qy; xy(La - 2, bc, qx, qy); burst(qx, qy, c3(255, 59, 212), 6); } else if (ba > La - 1) { score++; burst(Lc / 2.0f, vert ? 0 : Lc / 2.0f, c3(255, 220, 0), 10); serve(-1); } }
    clr(); auto Sx = [&](float a, float cc, C3 col, float al) { float x, y; xy(a, cc, x, y); set(x, y, col, al); };
    for (int cc = 0; cc < Lc; cc += 2) Sx(floorf((La - 1) / 2.0f), cc, c3(60, 60, 90), 1);
    for (int i = 0; i < 4; i++) { float br = i == 0 || i == 3 ? .7f : 1; Sx(0, p + i, c3(0, 229, 255), br); Sx(La - 1, iround(c) + i, c3(255, 59, 212), br); }
    for (int i = 0; i < min(score, 5); i++) Sx(2, i * 2, c3(0, 229, 255), .45f);
    for (int i = 0; i < cs; i++) Sx(La - 3, i * 2, c3(255, 59, 212), .45f);
    for (int i = 3; i >= 1; i--) { float qx, qy; xy(ta[i], tc4[i], qx, qy); splat(qx, qy, c3(120, 200, 255), .35f - i * .08f); }   // estela
    float qx, qy; xy(ba, bc, qx, qy); splat(qx, qy, c3(255, 255, 255));
  }
};

// ---- Flappy ----
struct Flappy : Juego {
  float y, vy, dist, sigX; int t, ala, ultG; struct Pp { float x; int g, gp; bool s; }; std::vector<Pp> pp;
  static constexpr float GRAV = .06f, ALETEO = -.55f;
  static const int SEP = 9;                        // columnas entre un tubo y el siguiente (entra uno y medio en pantalla)
  void init() override { y = H / 2.0f; vy = 0; pp.clear(); t = 0; score = 0; ala = 0; dist = 0; sigX = 4; ultG = -1; }
  void in(char b) override { if (b == 'U' || b == 'A') { vy = ALETEO; ala = 4; } }
  void ai(int) override { float tg = H / 2.0f; for (auto& p : pp) if (p.x + 2 >= 3) { tg = p.g + (p.gp - 1) / 2.0f; break; } if (y > tg && vy > -.1f) in('A'); }
  int hueco() { return score < 8 ? 7 : score < 20 ? 6 : 5; }
  void f(int k) override {
    vy += GRAV; y += vy; if (y < 0) { y = 0; vy = 0; } if (y > H - 2) { over = true; return; }
    if (ala > 0) ala--;
    t++; float ps = fminf(.34f, .25f + score * .004f); dist += ps;
    // Tubos: siempre a la misma distancia y el hueco nuevo nunca está más lejos de lo que se puede llegar
    sigX -= ps;
    if (sigX <= 0) {
      int gap = hueco(), maxG = H - 2 - gap, g;
      if (ultG < 0) g = (maxG + 1) / 2;
      else { int salto = 4; int lo = max(1, ultG - salto), hi = min(maxG, ultG + salto); g = lo + (int)(rnd() * (hi - lo + 1)); }
      pp.push_back({ (float)W, g, gap, false }); ultG = g; sigX += SEP;
    }
    for (auto& p : pp) { p.x -= ps; if (!p.s && p.x + 2 < 4) { p.s = true; score++; burst(4, y, c3(255, 220, 0), 5); } }
    for (size_t i = 0; i < pp.size();) if (pp[i].x > -3) i++; else pp.erase(pp.begin() + i);
    int yr = iround(y); for (auto& p : pp) { int px = iround(p.x); if ((px <= 5 && px + 1 >= 4) && (yr < p.g || yr > p.g + p.gp - 1)) over = true; }
    // Dibujo: atardecer, ciudad lejana que se mueve lento, tubos con brillo y borde, pájaro con ala
    clr(); cielo(c3(20, 10, 60), c3(255, 90, 60), 0, H - 1);
    for (int x = 0; x < W; x++) { int s = (x + (int)(dist * .3f)); int alto = 2 + ((s * 7) % 5 == 0 ? 2 : (s * 3) % 4 == 0 ? 1 : 0); for (int yy = H - 1 - alto; yy < H - 1; yy++) set(x, yy, c3(40, 20, 70)); }
    for (int x = 0; x < W; x++) set(x, H - 1, ((x + (int)(dist * 1)) % 3) ? c3(200, 170, 60) : c3(120, 90, 30));
    for (auto& p : pp) for (int yy = 0; yy < H - 1; yy++) if (yy < p.g || yy > p.g + p.gp - 1) {
      bool borde = yy == p.g - 1 || yy == p.g + p.gp;
      set(p.x, yy, borde ? c3(170, 255, 120) : c3(60, 210, 70)); set(p.x + 1, yy, borde ? c3(90, 200, 60) : c3(20, 120, 40)); }
    C3 cuerpo = c3(255, 215, 0);
    set(4, yr, cuerpo); set(5, yr, c3(255, 120, 0));
    set(3, ala > 0 ? yr - 1 : yr, c3(255, 245, 160), .9f);   // ala: arriba cuando aletea
    puntaje(score, c3(255, 255, 255), .7f);
  }
};

// ---- Breakout ----
struct Breakout : Juego {
  int bw, px, lives; float sp, bx, by, vx, vy; struct Br { int x, y, c; }; std::vector<Br> br; float tx[3], ty[3];
  void bricks() { br.clear(); int rows = H >= 20 ? 5 : 4; for (int r = 0; r < rows; r++) for (int c = 0; c < W / bw; c++) br.push_back({ c * bw, 2 + r, r }); }
  void serve() { bx = px + 2; by = H - 2.5f; vx = (rnd() < .5f ? -1 : 1) * .2f; vy = -sp; for (int i = 0; i < 3; i++) { tx[i] = bx; ty[i] = by; } }
  void init() override { bw = W % 2 == 0 ? 2 : 3; px = W / 2 - 2; lives = 3; score = 0; sp = .28f; bricks(); serve(); }
  void in(char b) override { if (b == 'L') px = max(0, px - 1); if (b == 'R') px = min(W - 4, px + 1); }
  void ai(int k) override { if (k % 2) return; float t = bx - 2; if (px < t - .6f) in('R'); else if (px > t + .6f) in('L'); }
  void f(int k) override {
    for (int i = 2; i > 0; i--) { tx[i] = tx[i - 1]; ty[i] = ty[i - 1]; } tx[0] = bx; ty[0] = by;
    float nx = bx + vx, ny = by + vy; if (nx < 0 || nx >= W) { vx *= -1; nx = bx + vx; } if (ny < 0) { vy *= -1; ny = by + vy; }
    int cx = (int)floorf(nx), cy = (int)floorf(ny);
    for (size_t i = 0; i < br.size(); i++) if (cy == br[i].y && cx >= br[i].x && cx < br[i].x + bw) { burst(br[i].x + bw / 2.0f, br[i].y, ROWC[br[i].c], 7); br.erase(br.begin() + i); score++; vy *= -1.03f; vy = clampf(vy, -.55f, .55f); ny = by + vy; break; }
    if (vy > 0 && ny >= H - 1 && ny < H && nx >= px - .5f && nx < px + 4.5f) { vy = -fabsf(vy); vx = clampf(vx + (nx - (px + 2)) * .07f, -.45f, .45f); if (fabsf(vx) < .08f) vx = .08f; ny = H - 1.1f; burst(nx, H - 1, c3(0, 229, 255), 3); }
    bx = nx; by = ny; if (by > H + .5f) { lives--; for (int x = 0; x < W; x += 2) burst(x, H - 1, c3(255, 40, 40), 2); if (lives <= 0) { over = true; return; } serve(); }
    if (br.empty()) { sp = fminf(.5f, sp * 1.12f); for (int x = 0; x < W; x += 2) burst(x, 3, hsl(x * 25.0f, 100, 60), 4); bricks(); serve(); }
    clr(); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if ((x * 3 + y * 5 + k / 6) % 23 == 0) set(x, y, c3(20, 20, 50));   // fondo con puntitos
    for (auto& b : br) for (int i = 0; i < bw; i++) set(b.x + i, b.y, i == 0 ? mixc(ROWC[b.c], c3(255, 255, 255), .3f) : ROWC[b.c], i == bw - 1 ? .55f : .9f);
    for (int i = 0; i < 4; i++) set(px + i, H - 1, i == 0 || i == 3 ? c3(0, 150, 200) : c3(120, 240, 255));
    for (int i = 0; i < lives; i++) set(W - 1 - i * 2, 0, c3(255, 59, 212), .8f);
    for (int i = 2; i >= 1; i--) set(floorf(tx[i]), floorf(ty[i]), c3(150, 200, 255), .3f - i * .08f);
    set(floorf(bx), floorf(by), c3(255, 255, 255));
  }
};

// ---- Invasores (juego) ----
struct Invasores : Juego {
  int sx, waves, dx, speed, t; struct Al { int x, y, r; }; std::vector<Al> al; bool hayB; float bxx, byy; struct Bo { float x, y; }; std::vector<Bo> bombs;
  void wave() { al.clear(); int cols = max(3, (W + 1) / 4 - 1), rows = 3; for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) al.push_back({ 1 + c * 4, 1 + r * 3, r }); dx = 1; speed = max(3, 12 - waves * 2); waves++; }
  void init() override { sx = iround(CX); score = 0; waves = 0; wave(); hayB = false; bombs.clear(); t = 0; }
  void in(char b) override { if (b == 'L') sx = max(1, sx - 1); if (b == 'R') sx = min(W - 2, sx + 1); if ((b == 'U' || b == 'A') && !hayB) { hayB = true; bxx = sx; byy = H - 3; } }
  void ai(int k) override {
    if (k % 2) return;
    for (auto& m : bombs) if (m.y > H - 7 && abs(iround(m.x) - sx) <= 1) { in(m.x >= sx ? 'L' : 'R'); return; }
    Al* tg = nullptr; float bd = 99; for (auto& a : al) { float d = abs(a.x + 1 - sx) - a.y * .1f; if (d < bd) { bd = d; tg = &a; } }
    if (!tg) return; if (tg->x + 1 < sx) in('L'); else if (tg->x + 1 > sx) in('R'); else in('A');
  }
  void f(int) override {
    t++;
    if (t % speed == 0 && !al.empty()) { int mn = 99, mx = -99; for (auto& a : al) { mn = min(mn, a.x); mx = max(mx, a.x); }
      if (mx + 3 + dx > W || mn + dx < 0) { dx *= -1; for (auto& a : al) a.y++; } else for (auto& a : al) a.x += dx; }
    // Bombas: pocas a la vez y nunca dos pegadas (siempre se pueden esquivar)
    if (!al.empty() && rnd() < .025f + waves * .006f && (int)bombs.size() < min(6, 2 + waves)) { Al& a = al[(int)(rnd() * al.size())]; float bxn = a.x + 1;
      bool cerca = false; for (auto& m : bombs) if (fabsf(m.x - bxn) < 3 && m.y > H - 10) cerca = true;
      if (!cerca) bombs.push_back({ bxn, (float)a.y + 2 }); }
    for (auto& m : bombs) m.y += .25f; for (size_t i = 0; i < bombs.size();) if (bombs[i].y < H) i++; else bombs.erase(bombs.begin() + i);
    for (auto& m : bombs) if (iround(m.y) >= H - 2 && abs(iround(m.x) - sx) <= 1) { burst(sx, H - 2, c3(0, 229, 255), 14); over = true; return; }
    if (hayB) { byy -= .8f; bool hit = false;
      for (size_t i = 0; i < al.size(); i++) { Al& a = al[i]; if (bxx >= a.x && bxx <= a.x + 2 && iround(byy) >= a.y && iround(byy) <= a.y + 1) {
        burst(a.x + 1, a.y + .5f, a.r + 1 < 5 ? ROWC[a.r + 1] : c3(255, 255, 255), 9); al.erase(al.begin() + i); score++; hayB = false; hit = true; if (al.size() % 4 == 0) speed = max(3, speed - 1); break; } }
      if (!hit && byy < 0) hayB = false; }
    for (auto& a : al) if (a.y >= H - 4) { over = true; return; }
    if (al.empty()) wave();
    clr(); for (int i = 0; i < NST; i++) { int yy = (STY[i] + t / 6) % H; set(STX[i], yy, c3(120, 120, 200), .35f); }   // estrellas que bajan
    static const char* F1[2] = { "###", "#.#" }; static const char* F2[2] = { "###", ".#." };
    for (auto& a : al) { bmp((t / 8) % 2 ? F1 : F2, 2, a.x, a.y, '#', a.r + 1 < 5 ? ROWC[a.r + 1] : c3(255, 255, 255)); set(a.x + 1, a.y, c3(255, 255, 255), .5f); }
    for (auto& m : bombs) { set(m.x, m.y, c3(255, 60, 60)); set(m.x, m.y - 1, c3(255, 60, 60), .3f); }
    if (hayB) { splat(bxx, byy, c3(255, 255, 150)); set(bxx, byy + 1, c3(255, 255, 150), .3f); }
    set(sx, H - 2, c3(180, 255, 255)); for (int i = -1; i < 2; i++) set(sx + i, H - 1, i ? c3(0, 160, 200) : c3(0, 229, 255));
  }
};

// ---- Carrera ----
struct Carrera : Juego {
  int Lx[3], l; float d, sp, nx; struct Car { int l; float y; C3 c; }; std::vector<Car> cars;
  void init() override { for (int i = 0; i < 3; i++) Lx[i] = 1 + (int)floorf(i * (W - 2) / 3.0f + ((W - 2) / 3.0f - 2) / 2); l = 1; cars.clear(); d = 0; sp = .3f; score = 0; nx = 4; }
  void in(char b) override { if (b == 'L') l = max(0, l - 1); if (b == 'R') l = min(2, l + 1); }
  bool bad(int ll) { for (auto& c : cars) if (c.l == ll && c.y > H - 13 && c.y < H - 1) return true; return false; }
  void ai(int k) override { if (k % 3) return; if (!bad(l)) return; for (int ll : { l - 1, l + 1 }) if (ll >= 0 && ll < 3 && !bad(ll)) { in(ll < l ? 'L' : 'R'); return; } }
  void f(int) override {
    d += sp; sp = fminf(.7f, .3f + d * .0012f); nx -= sp;
    // Autos de a filas: entre fila y fila siempre hay lugar para cambiarte de carril (aunque sean dos)
    if (nx <= 0) { int ll = (int)(rnd() * 3); C3 c1 = hsl(rnd() * 360, 90, 55); cars.push_back({ ll, -3, c1 });
      if (rnd() < .3f) cars.push_back({ (ll + 1 + (int)(rnd() * 2)) % 3, -3, hsl(rnd() * 360, 90, 55) });
      nx = 3 + 3 + sp * 14 + rnd() * (8 - fminf(5, d * .004f)); }
    for (auto& c : cars) c.y += sp; for (size_t i = 0; i < cars.size();) if (cars[i].y > H) { score++; cars.erase(cars.begin() + i); } else i++;
    int py = H - 4; for (auto& c : cars) if (c.l == l && c.y + 3 > py && c.y < py + 3) { burst(Lx[l] + .5f, py + 1, c3(255, 160, 0), 14); over = true; return; }
    clr();
    for (int y = 0; y < H; y++) { int s = (y + (int)floorf(d)); for (int x = 1; x < W - 1; x++) set(x, y, c3(28, 28, 34));
      set(0, y, s % 4 < 2 ? c3(230, 230, 230) : c3(210, 30, 30)); set(W - 1, y, s % 4 < 2 ? c3(230, 230, 230) : c3(210, 30, 30));
      if (s % 4 < 2) { set(1 + (W - 2) / 3, y, c3(200, 200, 120), .6f); set(1 + (W - 2) * 2 / 3, y, c3(200, 200, 120), .6f); } }
    auto auto_ = [&](int x, float y, C3 c, bool mio) {
      set(x, y, mio ? c3(170, 230, 255) : mulc(c, .6f)); set(x + 1, y, mio ? c3(170, 230, 255) : mulc(c, .6f));   // parabrisas / trompa
      set(x, y + 1, c); set(x + 1, y + 1, c);
      set(x, y + 2, mio ? c3(255, 60, 40) : mixc(c, c3(255, 255, 255), .4f)); set(x + 1, y + 2, mio ? c3(255, 60, 40) : mixc(c, c3(255, 255, 255), .4f));
    };
    for (auto& c : cars) { auto_(Lx[c.l], c.y, c.c, false); set(Lx[c.l], c.y + 3, c3(255, 200, 80), .25f); set(Lx[c.l] + 1, c.y + 3, c3(255, 200, 80), .25f); }
    int px = Lx[l]; set(px, py - 1, c3(255, 255, 200), .25f); set(px + 1, py - 1, c3(255, 255, 200), .25f);   // luces
    for (int j = 0; j < 3; j++) { set(px, py + j, c3(255, 40, 40)); set(px + 1, py + j, c3(255, 40, 40)); }
    set(px, py, c3(170, 230, 255)); set(px + 1, py, c3(170, 230, 255));
  }
};

// ---- Stacker ----
struct Stacker : Juego {
  struct Row { int x, w; }; std::vector<Row> rows; int w, x, dir, t, round_; struct Cae { float x, y, vy; C3 c; }; std::vector<Cae> caen;
  void init() override { rows.clear(); caen.clear(); w = 4; x = 0; dir = 1; t = 0; score = 0; round_ = 0; }
  void in(char b) override {
    if (b != 'A' && b != 'U' && b != 'D') return; int lvl = rows.size();
    C3 col = hsl(lvl * 18.0f, 100, 55);
    if (lvl > 0) { Row p = rows[lvl - 1]; int l = max(x, p.x), r = min(x + w, p.x + p.w); if (r <= l) { for (int xx = x; xx < x + w; xx++) caen.push_back({ (float)xx, (float)(H - 1 - lvl), 0, col }); over = true; return; }
      for (int xx = x; xx < x + w; xx++) if (xx < l || xx >= r) caen.push_back({ (float)xx, (float)(H - 1 - lvl), 0, col }); w = r - l; x = l; }
    rows.push_back({ x, w }); score = round_ * H + rows.size();
    if ((int)rows.size() == iround(H / 3.0f)) w = min(w, 3); if ((int)rows.size() == iround(2 * H / 3.0f)) w = min(w, 2);
    if ((int)rows.size() >= H) { round_++; for (int xx = 0; xx < W; xx += 2) burst(xx, 0, c3(255, 220, 0), 4); rows.clear(); w = 4; }
    x = 0; dir = 1; t = 0;
  }
  void ai(int) override { int lvl = rows.size(); if (t != 0) return; if (lvl == 0) { if (x == W / 2 - 2) in('A'); return; } if (x == rows[lvl - 1].x || rnd() < .015f) in('A'); }
  void f(int k) override {
    int spd = max(2, 7 - (int)rows.size() / 4 - round_); t++;
    if (t >= spd) { t = 0; x += dir; if (x + w > W || x < 0) { dir *= -1; x += 2 * dir; } }
    clr(); for (int y = 0; y < H; y++) for (int xx = 0; xx < W; xx++) set(xx, y, hsl(250 + y * 4.0f, 60, 6));
    for (size_t i = 0; i < rows.size(); i++) for (int j = 0; j < rows[i].w; j++) set(rows[i].x + j, H - 1 - i, hsl(i * 18.0f, 100, j == 0 ? 62 : 50));
    for (size_t i = 0; i < caen.size();) { Cae& c = caen[i]; c.vy += .08f; c.y += c.vy; set(c.x, c.y, c.c, .8f); if (c.y < H + 1) i++; else caen.erase(caen.begin() + i); }
    int y = H - 1 - rows.size(); float br = .75f + .25f * fabsf(fsin(k * .3f));
    for (int j = 0; j < w; j++) set(x + j, y, c3(255, 255, 255), br);
  }
};

// ---- Simón ----
struct Simon : Juego {
  std::vector<char> seq; char lit; int lt, ph, t, pos;   // ph: 0 mostrar, 1 ingresar, 2 esperar
  C3 col(char b) { return b == 'U' ? c3(40, 255, 90) : b == 'R' ? c3(255, 40, 40) : b == 'D' ? c3(40, 120, 255) : c3(255, 210, 0); }
  void next() { static const char D[4] = { 'U', 'R', 'D', 'L' }; seq.push_back(D[(int)(rnd() * 4)]); ph = 0; t = -12; pos = 0; }
  void init() override { seq.clear(); score = 0; lit = 0; lt = 0; next(); }
  void in(char b) override { if (ph != 1 || !(b == 'U' || b == 'R' || b == 'D' || b == 'L')) return; lit = b; lt = 6;
    if (b == seq[pos]) { pos++; if (pos == (int)seq.size()) { score = seq.size(); ph = 2; t = 0; for (int i = 0; i < 4; i++) burst(CX, CY, hsl(i * 90.0f, 100, 60), 3); } } else over = true; }
  void ai(int k) override { if (ph != 1 || k % 9) return; static const char D[4] = { 'U', 'R', 'D', 'L' }; in(seq.size() > 6 && rnd() < .15f ? D[(int)(rnd() * 4)] : seq[pos]); }
  void reg(char b, C3 c, float a) { int sw = (int)(W * .27f), bh = (int)(H * .25f); int bx, by, bw, bhh;
    if (b == 'U') { bx = sw; by = 0; bw = W - 2 * sw; bhh = bh; } else if (b == 'D') { bx = sw; by = H - bh; bw = W - 2 * sw; bhh = bh; }
    else if (b == 'L') { bx = 0; by = bh; bw = sw; bhh = H - 2 * bh; } else { bx = W - sw; by = bh; bw = sw; bhh = H - 2 * bh; }
    for (int y = 0; y < bhh; y++) for (int x = 0; x < bw; x++) { bool bordeExt = (b == 'U' && y == 0) || (b == 'D' && y == bhh - 1) || (b == 'L' && x == 0) || (b == 'R' && x == bw - 1);
      set(bx + x, by + y, a > .5f && bordeExt ? mixc(c, c3(255, 255, 255), .5f) : c, a); } }
  void f(int) override {
    if (ph == 0) { t++; int st = max(6, 12 - (int)seq.size()), i = t >= 0 ? t / st : -1;
      if (t >= 0 && i < (int)seq.size()) lit = t % st < st * .65f ? seq[i] : 0; else if (i >= (int)seq.size()) { ph = 1; lit = 0; } }
    else if (ph == 2) { t++; if (t > 15) next(); }
    if (ph != 0) { if (lt > 0) lt--; else lit = 0; }
    clr(); for (char b : { 'U', 'R', 'D', 'L' }) reg(b, col(b), lit == b ? 1 : .13f);
    char s[12]; snprintf(s, sizeof(s), "%d", (int)seq.size()); str3(s, (W - strW3(s)) / 2, (H - 5) / 2, [&](int, int) { return ph == 1 ? c3(255, 255, 255) : c3(130, 130, 150); });
  }
};

static Tetris jTetris; static Dino jDino; static Snake jSnake; static Pong jPong; static Flappy jFlappy;
static Breakout jBreakout; static Invasores jInvasores; static Carrera jCarrera; static Stacker jStacker; static Simon jSimon;
static Juego* const JUEGOS[] = { &jTetris, &jDino, &jSnake, &jPong, &jFlappy, &jBreakout, &jInvasores, &jCarrera, &jStacker, &jSimon };
static const int CANT_JUEGOS = sizeof(JUEGOS) / sizeof(JUEGOS[0]);
static uint16_t records[CANT_JUEGOS];

void panelCargarRecords() {
  Preferences p; p.begin("panel", true);
  if (p.getBytesLength("rec") == sizeof(records)) p.getBytes("rec", records, sizeof(records)); else memset(records, 0, sizeof(records));
  p.end();
}
static void guardarRecords() { Preferences p; p.begin("panel", false); p.putBytes("rec", records, sizeof(records)); p.end(); }

// ================= Fiestas =================
struct Item { int8_t a; const char* t; uint8_t s; uint8_t col; uint8_t bg; uint8_t fr, fg, fb; };   // a = -1 → texto
enum { TC_PALETA, TC_DORADO, TC_FUEGO, TC_FIJO };
enum { BG_NEGRO, BG_ESTRELLAS, BG_PLASMA, BG_FUEGO, BG_AURORA, BG_ECUALIZADOR };
#define AN(id, seg) { id, nullptr, seg, 0, 0, 0, 0, 0 }
#define TX(txt, col, bg) { -1, txt, 0, col, bg, 0, 0, 0 }
#define TXF(txt, bg, r, g, b) { -1, txt, 0, TC_FIJO, bg, r, g, b }
static const Item FI_EST[] = { AN(A_BIRRETE, 7), TX("PROMO 2026", TC_PALETA, BG_PLASMA), AN(A_CONFETI, 6), AN(A_ECUALIZADOR, 7), TX("EGRESADOS", TC_PALETA, BG_ESTRELLAS), AN(A_PULSO, 6) };
static const Item FI_SPACE[] = { AN(A_ESTRELLAS, 6), AN(A_INVASORES, 9), TX("SPACELAND", TC_PALETA, BG_ESTRELLAS), AN(A_VORTICE, 6), AN(A_MATRIX, 6) };
static const Item FI_MOON[] = { AN(A_LUNA, 8), AN(A_AURORA, 8), TXF("FULL MOON", BG_AURORA, 220, 220, 255), AN(A_NEVADA, 8), AN(A_ONDAS, 6) };
static const Item FI_VEN[] = { AN(A_MASCARA, 8), AN(A_CALEIDO, 7), TX("VENECIANA", TC_DORADO, BG_NEGRO), AN(A_DISCO, 6) };
static const Item FI_DIS[] = { AN(A_OJOS, 7), TX("ADIVINA DE QUE ESTOY DISFRAZADO", TC_PALETA, BG_NEGRO), AN(A_PACMAN, 7), AN(A_EMOJI, 8) };
static const Item FI_REV[] = { AN(A_CUENTA, 22), AN(A_FUEGOS, 8), TX("FELIZ 2027", TC_DORADO, BG_FUEGO), AN(A_CONFETI, 6), AN(A_PULSO, 6) };
static const Item FI_MOU[] = { AN(A_MOLINO, 8), TX("MOULIN BLEU", TC_PALETA, BG_PLASMA), AN(A_GOTAS, 7), AN(A_DISCO, 6) };
static const Item FI_BIZ[] = { AN(A_GLITCH, 7), TXF("ERROR 404: SUE^O NO ENCONTRADO", BG_NEGRO, 255, 40, 40), AN(A_VIDA, 9), AN(A_CARGA, 9), AN(A_LAVA, 7) };
struct Fiesta { const Item* it; uint8_t n; uint8_t pal; };
#define FIE(arr, pal) { arr, sizeof(arr) / sizeof(arr[0]), pal }
static const Fiesta FIESTAS[] = { FIE(FI_EST, P_PROMO), FIE(FI_SPACE, P_NEON), FIE(FI_MOON, P_LUNA), FIE(FI_VEN, P_DORADO),
                                  FIE(FI_DIS, P_ARCOIRIS), FIE(FI_REV, P_FUEGO), FIE(FI_MOU, P_OCEANO), FIE(FI_BIZ, P_ACIDO) };
static const int CANT_FIESTAS = sizeof(FIESTAS) / sizeof(FIESTAS[0]);

// "Mi fiesta": lista armada en la app ("a4.8|tHOLA|a10.6")
static Item propItems[16]; static char propTxt[16][42]; static Fiesta propia = { propItems, 0, P_ARCOIRIS };
void panelListaPropia(const char* txt) {
  if (txt != listaPropia) { strncpy(listaPropia, txt, sizeof(listaPropia) - 1); listaPropia[sizeof(listaPropia) - 1] = 0; }
  char buf[sizeof(listaPropia)]; strcpy(buf, listaPropia);
  int n = 0;
  for (char* tok = strtok(buf, "|"); tok && n < 16; tok = strtok(NULL, "|")) {
    if (tok[0] == 'a') {
      int id = atoi(tok + 1); const char* pt = strchr(tok, '.'); int seg = pt ? atoi(pt + 1) : 8;
      if (id < 0 || id >= CANT_ANIMS) continue;
      propItems[n++] = { (int8_t)id, nullptr, (uint8_t)(seg < 2 ? 2 : seg > 120 ? 120 : seg), 0, 0, 0, 0, 0 };
    } else if (tok[0] == 't' && tok[1]) {
      strncpy(propTxt[n], tok + 1, 41); propTxt[n][41] = 0;
      propItems[n] = { -1, propTxt[n], 0, TC_PALETA, BG_ESTRELLAS, 0, 0, 0 }; n++;
    }
  }
  propia.n = n;
}
static const Fiesta& fiestaActual() {
  if (escena.fiesta == FIESTA_PROPIA && propia.n) return propia;
  return FIESTAS[escena.fiesta % CANT_FIESTAS];
}

// ================= Motor =================
static int k = 0, dur = 0x7FFFFFFF, idxF = 0; static bool waitBeat = false;
static const Item* item = nullptr; static Item itemPropio;
static Cols tCols; static uint8_t tCol, tBg, tModo; static C3 tFc; static const char* tTxt = ""; static int tPasos = 1;
static int gs = 0, gt = 0; static bool isRec = false; static unsigned long lastIn = 0;   // gs: 0 demo, 1 cuenta, 2 jugando, 3 fin
static Cols OVT_FIN, OVT_REC, YA;
static uint8_t colR = 0, colG = 229, colB = 255;   // color elegido en la app (para "color fijo")

static void setPal() {
  int id = escena.paleta ? escena.paleta - 1 : (escena.tipo == ESC_FIESTA ? fiestaActual().pal : P_ARCOIRIS);
  palCur = id == P_ARCOIRIS ? -1 : id;
}
static void snapshot() { memcpy(PR, OR_, sizeof(PR)); memcpy(PG, OG_, sizeof(PG)); memcpy(PB, OB_, sizeof(PB)); xf = 24; }

static void start(const Item* it, bool fixed, bool keepBuf) {
  snapshot(); item = it; k = 0; waitBeat = false; if (!keepBuf) clr(); setPal();
  if (it->a >= 0) { initAnim(it->a); dur = fixed ? it->s * 18 : 0x7FFFFFFF; }
  else {
    tTxt = it->t; tModo = escena.tipo == ESC_MENSAJE ? escena.txtModo % 3 : 0;
    tCols = textCols(it->t); if (tModo == 1) tCols = agrandar(tCols);
    tCol = it->col; tBg = it->bg; tFc = it->col == TC_FIJO && (it->fr | it->fg | it->fb) ? c3(it->fr, it->fg, it->fb) : c3(colR, colG, colB);
    static const int8_t BGA[6] = { -1, -1, A_PLASMA, A_FUEGO, A_AURORA, A_ECUALIZADOR };
    if (BGA[tBg] >= 0) initAnim(BGA[tBg]);
    int largo = tModo == 2 ? (int)strlen(tTxt) * 9 + H : (int)tCols.size() + W;
    tPasos = largo * 2 > 0 ? largo * 2 : 1;
    dur = fixed ? (int)ceilf(largo * 2.0f) : 0x7FFFFFFF;
  }
}

static void drawText(float kk) {
  static const int8_t BGA[6] = { -1, -1, A_PLASMA, A_FUEGO, A_AURORA, A_ECUALIZADOR };
  if (tBg == BG_NEGRO) clr(); else if (tBg == BG_ESTRELLAS) { clr(); stars(kk, c3(180, 180, 255), .15f, .5f); }
  else { anim(BGA[tBg], kk); if (tBg != BG_AURORA) fade(.45f); }
  int alto = tModo == 1 ? 14 : 7, ty = (H - alto) / 2;
  auto col = [&](int x, int y, int si) -> C3 {
    if (tCol == TC_PALETA) return tModo == 2 ? pc_((y + si) * 9 + kk * 3, 55) : pc_((x + si) * 9 + kk * 3, 55);
    if (tCol == TC_DORADO) return gold(x, y, kk);
    if (tCol == TC_FUEGO) return tModo == 2 ? c3(255, 60 + ((y + si) % 9) * 25, 40) : c3(255, 60 + (y - ty) * 30 / (alto / 7), 40);
    return tFc; };
  if (tModo == 2) drawVertical(tTxt, kk * .5f, col, tBg != BG_NEGRO);
  else drawScroll(tCols, kk * .5f, ty, col, tBg != BG_NEGRO, alto);
}

static void drawOver(Juego* g, int t, bool rec) {
  if (t < 14) { for (int i = 0; i < NP; i++) { R[i] = fminf(255, R[i] * .85f + 120 * (1 - t / 14.0f)); G[i] *= .6f; B[i] *= .6f; } return; }
  clr(); int y0 = max(0, (H - 16) / 2);
  drawScroll(rec ? OVT_REC : OVT_FIN, (t - 14) * .5f, y0, [&](int x, int, int s) { return rec ? hsl((x + s) * 12.0f, 100, 55) : c3(255, 70, 50); }, false);
  char s[12]; snprintf(s, sizeof(s), "%d", g->score);
  auto col = [&](int x, int y) { return rec ? hsl(x * 20.0f + t * 6, 100, 55) : gold(x, y, t); };
  if (strW7(s) <= W) str7(s, (W - strW7(s)) / 2, y0 + 9, col); else str3(s, (W - strW3(s)) / 2, y0 + 10, col);
}
static void drawCD(int t) {
  clr(); int n = 3 - t / 12;
  if (n > 0) { float r = fmaxf(W, H) * .5f - (t % 12) * .55f; C3 cs[3] = { c3(255, 60, 60), c3(255, 190, 0), c3(40, 255, 90) }; C3 c = cs[3 - n];
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float dd = fabsf(DIST_(x, y) - r); if (dd < .7f) add(x, y, c, .8f * (1 - dd / .7f)); }
    int px, py; ctr(10, 14, px, py); glyph7('0' + n, px, py, 2, [](int, int) { return c3(255, 255, 255); }); }
  else { bool fl = (t / 3) % 2; if (fl) for (int i = 0; i < NP; i++) { G[i] = 40; R[i] = 8; }
    int px, py; ctr(YA.size() - 1, 7, px, py);
    for (size_t x = 0; x < YA.size(); x++) for (int y = 0; y < 7; y++) if ((YA[x] >> y) & 1) set(x + px, y + py, fl ? c3(255, 255, 255) : c3(40, 255, 90)); }
}

static Juego* juegoActual() { return JUEGOS[escena.juego % CANT_JUEGOS]; }
static void startGame() { snapshot(); k = 0; lastIn = 0; gs = 0; gt = 0; sparks.clear(); palCur = -1; Juego* g = juegoActual(); g->over = false; g->init(); }

static void gameStep() {
  Juego* g = juegoActual(); gt++;
  if (gs == 0) { if (g->over) { drawOver(g, gt, false); if (gt > 60) { g->over = false; g->init(); gt = 0; } } else { g->ai(k); g->f(k); drawSparks(); if (g->over) gt = 0; } }
  else if (gs == 1) { drawCD(gt); if (gt >= 48) { gs = 2; gt = 0; } }
  else if (gs == 2) { g->f(k); drawSparks();
    if (g->over) { gs = 3; gt = 0; int id = escena.juego % CANT_JUEGOS; isRec = g->score > records[id]; if (isRec) { records[id] = g->score; guardarRecords(); } } }
  else { drawOver(g, gt, isRec); if (millis() - lastIn > 20000) { gs = 0; g->over = false; g->init(); gt = 0; } }
}

void panelBoton(char b) {
  if (escena.tipo != ESC_JUEGO) return;
  lastIn = millis(); Juego* g = juegoActual();
  if (gs == 0 || (gs == 3 && gt > 20)) { g->over = false; g->init(); sparks.clear(); gs = 1; gt = 0; return; }
  if (gs == 2) g->in(b);
}

// ================= Dibujo =================
static bool dibujoCambio = false;
static bool pjParte(const uint8_t* d, size_t n);
void panelDibujo(const uint8_t* d, size_t n) {
  if (!n) return;
  if (pjParte(d, n)) return;   // partes del proyecto del editor
  if (d[0] == 'C') memset(lienzo, 0, sizeof(lienzo));
  else if (d[0] == 'F' && n >= 1 + NP * 3 / 2) {          // cuadro entero en RGB444 (2 pixeles cada 3 bytes)
    for (int p = 0; p < NP; p += 2) {
      const uint8_t* q = d + 1 + p / 2 * 3;
      lienzo[p * 3] = (q[0] >> 4) * 17; lienzo[p * 3 + 1] = (q[0] & 15) * 17; lienzo[p * 3 + 2] = (q[1] >> 4) * 17;
      if (p + 1 < NP) { lienzo[p * 3 + 3] = (q[1] & 15) * 17; lienzo[p * 3 + 4] = (q[2] >> 4) * 17; lienzo[p * 3 + 5] = (q[2] & 15) * 17; }
    }
  } else if (d[0] == 'P') {                                  // pixeles sueltos: índice (2 bytes) + RGB444 (2 bytes)
    for (size_t i = 1; i + 3 < n; i += 4) {
      int idx = d[i] | (d[i + 1] << 8); if (idx >= NP) continue;
      lienzo[idx * 3] = (d[i + 2] >> 4) * 17; lienzo[idx * 3 + 1] = (d[i + 2] & 15) * 17; lienzo[idx * 3 + 2] = (d[i + 3] >> 4) * 17;
    }
  } else return;
  dibujoCambio = true;
}
bool panelDibujoCambio() { bool c = dibujoCambio; dibujoCambio = false; return c; }

// ================= Reloj y cuenta regresiva =================
static uint32_t horaBase = 0; static bool horaOk = false;
void panelHora(uint32_t localSeg) { horaBase = localSeg - millis() / 1000; horaOk = true; }
static uint32_t ahoraLocal() { return horaBase + millis() / 1000; }
static Cols cuentaTxt;
static int relojModoPj = -1;   // el editor elige reloj o cuenta por bloque
static void dosDigitos(int v, int y, float kk, int tono) {
  char s[3] = { (char)('0' + (v / 10) % 10), (char)('0' + v % 10), 0 };
  int x0 = (W - strW7(s)) / 2;
  str7(s, x0, y, [&](int x, int yy) { return pc_(tono + x * 6 + yy * 4 + kk * 2, 55); });
}
static void dibujarReloj(float kk) {
  clr(); stars(kk, c3(60, 60, 110), .1f, .25f);
  if (!horaOk) { str7("--", (W - strW7("--")) / 2, 6, [](int, int) { return c3(120, 120, 140); }); return; }
  uint32_t t = ahoraLocal();
  if ((relojModoPj >= 0 ? relojModoPj : escena.relojModo) == 0) {
    int hh = (t / 3600) % 24, mm = (t / 60) % 60, ss = t % 60;
    dosDigitos(hh, 1, kk, 0); dosDigitos(mm, 11, kk, 120);
    if (ss % 2 == 0) { set(CX - 1, 9, c3(200, 200, 255)); set(CX + 1, 9, c3(200, 200, 255)); }
    for (int x = 0; x < W; x++) if (x < ss * W / 60.0f) set(x, H - 1, pc_(x * 20 + kk * 3, 45), .8f);
    return;
  }
  // Cuenta regresiva
  if (!cuentaObjetivo) { str7("--", (W - strW7("--")) / 2, 6, [](int, int) { return c3(120, 120, 140); }); return; }
  long rem = (long)cuentaObjetivo - (long)t;
  if (rem > 10) {
    int a, b; long tot;
    if (rem >= 3600) { a = min(99L, rem / 3600); b = (rem / 60) % 60; tot = 60; }
    else { a = rem / 60; b = rem % 60; tot = 60; }
    dosDigitos(a, 1, kk, 200); dosDigitos(b, 11, kk, 300);
    set(CX, 9, rem >= 3600 ? c3(255, 200, 0) : c3(255, 80, 80), (t % 2) ? 1 : .3f);
    int seg = rem % tot; for (int x = 0; x < W; x++) if (x < seg * W / (float)tot) set(x, H - 1, c3(255, 60, 60), .7f);
  } else if (rem > 0) {
    float fr = (millis() % 1000) / 1000.0f; C3 c = rem <= 3 ? c3(255, 40, 40) : c3(255, 255, 255);
    float r = fmaxf(W, H) * .55f * (1 - fr);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float dd = fabsf(DIST_(x, y) - r); if (dd < .6f) add(x, y, c, .35f * (1 - dd / .6f)); }
    auto col = [&](int, int) { return c; }; int px, py;
    if (rem == 10) { ctr(11, 7, px, py); glyph7('1', px, py, 1, col); glyph7('0', px + 6, py, 1, col); }
    else { ctr(10, 14, px, py); glyph7('0' + rem, px, py, 2, col); }
  } else {   // ¡llegó!
    animFuegos();
    drawScroll(cuentaTxt, kk * .5f, (H - 7) / 2, [&](int x, int y, int) { return gold(x, y, kk); }, true);
  }
}


// ================= Año Nuevo (automático, por encima de cualquier escena) =================
// Avisos configurables ("FALTAN 30 MINUTOS" pasa una vez por encima de lo que se esté viendo),
// y SIEMPRE: a los 30 s toma la pantalla ("FALTAN" + segundos), a los 10 s los números gigantes,
// a las 00:00 fuegos + texto final durante 1 minuto. Después vuelve sola a lo que estaba.
struct AvisoAN { uint16_t min; char txt[40]; };
static AvisoAN anAvisos[12]; static int anN = 0;
static bool anActivo = true;
static char anFinal[48] = "FELIZ A^O NUEVO 2027";
static Cols anFinalCols, anFaltanCols, anAvisoCols;
static uint32_t anPrueba = 0;            // objetivo de una prueba (segundos locales), 0 = medianoche real
static int anAviso = -1; static unsigned long anAvisoDesde = 0; static float anAvisoPasos = 0;
static uint32_t anUltimoT = 0;
static bool anIniciado = false;
static float AR[NP], AG[NP], AB[NP];

static void anDefecto() {
  static const struct { uint16_t m; const char* t; } D[] = { { 60, "FALTA 1 HORA" }, { 30, "FALTAN 30 MINUTOS" }, { 15, "FALTAN 15 MINUTOS" },
    { 10, "FALTAN 10 MINUTOS" }, { 5, "FALTAN 5 MINUTOS" }, { 2, "FALTAN 2 MINUTOS" }, { 1, "FALTA 1 MINUTO" } };
  anN = 7; for (int i = 0; i < anN; i++) { anAvisos[i].min = D[i].m; strncpy(anAvisos[i].txt, D[i].t, 39); anAvisos[i].txt[39] = 0; }
}
static void anPreparar() { if (!anIniciado) { anIniciado = true; if (!anN) anDefecto(); anFinalCols = textCols(anFinal); anFaltanCols = textCols("FALTAN"); } }

// días desde 1970-01-01 de una fecha (algoritmo de H. Hinnant)
static long diasDesdeCivil(int y, int m, int d) {
  y -= m <= 2; long era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}
static int anioDeDias(long z) {
  z += 719468; long era = (z >= 0 ? z : z - 146096) / 146097; unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; int y = (int)yoe + era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100); unsigned mp = (5 * doy + 2) / 153; unsigned m = mp + (mp < 10 ? 3 : -9);
  return y + (m <= 2);
}
// La próxima medianoche de Año Nuevo (o la que acaba de pasar, durante el festejo)
static uint32_t anObjetivo(uint32_t t) {
  if (anPrueba) return anPrueba;
  long dias = (long)((t - 90) / 86400); int y = anioDeDias(dias);
  return (uint32_t)diasDesdeCivil(y + 1, 1, 1) * 86400UL;
}

// Configuración (desde la app, y lo guardado al arrancar). Devuelve true si era de Año Nuevo.
bool panelAnioNuevoParam(const char* par, const char* val) {
  anPreparar();
  if (!strcmp(par, "ny")) { anActivo = atoi(val) != 0; return true; }
  if (!strcmp(par, "nyf")) { strncpy(anFinal, val[0] ? val : "FELIZ A^O NUEVO 2027", sizeof(anFinal) - 1); anFinal[sizeof(anFinal) - 1] = 0; anFinalCols = textCols(anFinal); return true; }
  if (!strcmp(par, "nya")) {   // "60:FALTA 1 HORA|30:FALTAN 30 MINUTOS|..." (vacío = ninguno)
    anN = 0; const char* p = val;
    while (*p && anN < 12) {
      const char* fin = strchr(p, '|'); size_t largo = fin ? (size_t)(fin - p) : strlen(p);
      const char* dos = (const char*)memchr(p, ':', largo);
      if (dos) {
        int m = atoi(p); size_t lt = largo - (dos + 1 - p); if (lt > 39) lt = 39;
        if (m > 0 && m <= 1440 && lt) { anAvisos[anN].min = m; memcpy(anAvisos[anN].txt, dos + 1, lt); anAvisos[anN].txt[lt] = 0; anN++; }
      }
      if (!fin) break; p = fin + 1;
    }
    anAviso = -1; return true;
  }
  if (!strcmp(par, "nyp")) {   // prueba: la "medianoche" en v segundos (0 = cancelar)
    long v = atol(val); anPrueba = (v > 0 && horaOk) ? ahoraLocal() + v : 0; anUltimoT = 0; anAviso = -1; return true;
  }
  return false;
}
// Segundos que faltan (negativo = ya pasó). -999999 si la matriz no sabe la hora.
long panelAnioNuevoFalta() { if (!horaOk) return -999999; uint32_t t = ahoraLocal(); return (long)anObjetivo(t) - (long)t; }

// ¿Toma la pantalla entera? (últimos 30 s y el festejo)
static bool anToma(long rem) { return (anActivo || anPrueba) && horaOk && rem <= 30 && rem > -60; }
// Revisa si toca un aviso (cuando el reloj cruza "faltan N minutos"; no repite ni muestra avisos viejos)
static long anRevisar() {
  if (!horaOk || !(anActivo || anPrueba)) { anAviso = -1; return 999999; }
  anPreparar();
  uint32_t t = ahoraLocal(); uint32_t obj = anObjetivo(t); long rem = (long)obj - (long)t;
  if (anUltimoT && t != anUltimoT && rem > 30) {
    for (int i = 0; i < anN; i++) {
      long cuando = (long)obj - anAvisos[i].min * 60L;
      if ((long)anUltimoT < cuando && (long)t >= cuando) { anAviso = i; anAvisoDesde = millis(); anAvisoCols = textCols(anAvisos[i].txt); }
    }
  }
  anUltimoT = t;
  if (anPrueba && rem <= -60) { anPrueba = 0; anAviso = -1; }   // terminó la prueba
  if (anToma(rem)) anAviso = -1;
  return rem;
}
bool panelAnioNuevoToma() { return anToma(anRevisar()); }
bool panelAnioNuevoAviso() { anRevisar(); return anAviso >= 0; }

static void anDibujarCuenta(long rem, float kk) {
  clr(); stars(kk, c3(60, 60, 110), .1f, .25f);
  float fr = (millis() % 1000) / 1000.0f;
  if (rem > 10) {   // FALTAN + segundos
    drawScroll(anFaltanCols, kk * .5f, 1, [&](int x, int y, int) { return gold(x, y, kk); }, true);
    C3 c = rem <= 15 ? c3(255, 120, 60) : c3(255, 255, 255);
    char s[3] = { (char)('0' + rem / 10), (char)('0' + rem % 10), 0 }; int w = strW7(s);
    str7(s, (W - w) / 2, 11, [&](int, int) { return c; });
    for (int x = 0; x < W; x++) if (x < (1 - fr) * W) set(x, H - 1, c3(255, 60, 60), .8f);
  } else if (rem > 0) {   // números gigantes con anillos (como la cuenta regresiva original)
    C3 c = rem <= 3 ? c3(255, 40, 40) : c3(255, 255, 255);
    float r = fmaxf(W, H) * .55f * (1 - fr);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float dd = fabsf(DIST_(x, y) - r); if (dd < .6f) add(x, y, c, .35f * (1 - dd / .6f)); }
    auto col = [&](int, int) { return c; }; int px, py;
    if (rem == 10) { ctr(11, 7, px, py); glyph7('1', px, py, 1, col); glyph7('0', px + 6, py, 1, col); }
    else { ctr(10, 14, px, py); glyph7('0' + rem, px, py, 2, col); }
  } else {   // ¡Feliz año!
    animFuegos();
    drawScroll(anFinalCols, kk * .5f, (H - 7) / 2, [&](int x, int y, int) { return gold(x, y, kk); }, true);
  }
}

// Se llama después de los pasos de la escena: pone el Año Nuevo encima (o en lugar) de lo que hay.
static void anioNuevo(bool huboPaso) {
  if (!horaOk || !(anActivo || anPrueba)) return;
  long rem = anRevisar();
  bool toma = anToma(rem);
  if (!toma && anAviso < 0) return;
  if (!huboPaso) return;
  float kk = millis() * .018f;
  memcpy(AR, R, sizeof(R)); memcpy(AG, G, sizeof(G)); memcpy(AB, B, sizeof(B));   // el estado de la escena no se toca
  if (toma) {
    anDibujarCuenta(rem, kk);
    memcpy(OR_, R, sizeof(R)); memcpy(OG_, G, sizeof(G)); memcpy(OB_, B, sizeof(B));
    memcpy(LR, R, sizeof(R)); memcpy(LG, G, sizeof(G)); memcpy(LB, B, sizeof(B));
    fraccion = 1;
  } else {
    // Aviso: pasa una vez por encima de lo que se ve, con una franja oscura detrás para que se lea
    float s = (millis() - anAvisoDesde) * .009f;
    if (s > anAvisoCols.size() + W + 2) { anAviso = -1; }
    else {
      int y0 = (H - 7) / 2;
      for (int i = 0; i < NP; i++) { R[i] = OR_[i]; G[i] = OG_[i]; B[i] = OB_[i]; }
      if (escena.tipo == ESC_BASICO) clr();
      for (int y = y0 - 2; y <= y0 + 8; y++) for (int x = 0; x < W; x++) { int i = y * W + x; R[i] *= .25f; G[i] *= .25f; B[i] *= .25f; }
      drawScroll(anAvisoCols, s, y0, [&](int x, int y, int) { return gold(x, y, kk); }, true);
      memcpy(OR_, R, sizeof(R)); memcpy(OG_, G, sizeof(G)); memcpy(OB_, B, sizeof(B));
      memcpy(LR, R, sizeof(R)); memcpy(LG, G, sizeof(G)); memcpy(LB, B, sizeof(B));
      fraccion = 1;
    }
  }
  memcpy(R, AR, sizeof(R)); memcpy(G, AG, sizeof(G)); memcpy(B, AB, sizeof(B));
}

// ================= Proyecto (editor tipo video) =================
// Dos pistas: FONDO (bloques uno detrás del otro, con transición de entrada) y TEXTO (mensajes
// encima, cada uno con su inicio y duración). Llega armado desde la app por Bluetooth.
struct PjClip { uint8_t tipo, anim; uint32_t dur; uint8_t vel, bri, pal, mus, r, g, b, trans; uint16_t transMs; };
struct PjTexto { uint32_t ini, dur; uint8_t col, r, g, b, modo, pos, vel; uint16_t fadeMs; char txt[42]; Cols cols; };
enum { PJ_ANIM, PJ_DIBUJO, PJ_RELOJ, PJ_CUENTA, PJ_COLOR, PJ_NEGRO };
enum { TR_CORTE, TR_FUNDIDO, TR_BARRIDO_DER, TR_BARRIDO_IZQ, TR_BARRIDO_ARR, TR_BARRIDO_ABA, TR_CIRCULO, TR_DESLIZAR_IZQ, TR_DESLIZAR_ARR,
       TR_DISOLVER, TR_DESTELLO, TR_NEGRO, CANT_TR };
#define PJ_MAX_CLIPS 40
#define PJ_MAX_TEXTOS 20
#define PJ_MAX_BYTES 2400
static PjClip pjC[PJ_MAX_CLIPS]; static int pjNC = 0;
static PjTexto pjT[PJ_MAX_TEXTOS]; static int pjNT = 0;
static bool pjLoop = true; static uint32_t pjTotal = 1;
static uint8_t pjBuf[PJ_MAX_BYTES]; static uint8_t pjRaw[PJ_MAX_BYTES]; static uint16_t pjLen = 0; static bool pjNuevo = false;
static unsigned long pjT0 = 0; static uint32_t pjPos = 0; static bool pjPausa = false; static bool pjSeek = true;
static int pjActual = -1, pjViejo = -1; static uint32_t pjDesde = 0;   // clip actual y cuándo empezó (ms del proyecto)
static int pjK = 0, pjKViejo = 0; static float pjAcc = 0, pjAccViejo = 0; static bool pjViejoVivo = false;
static float VR[NP], VG[NP], VB[NP];   // estado del clip que se va (mientras dura la transición)
static float SR[NP], SG[NP], SB[NP];   // copia del estado del clip actual
static float UR[NP], UG[NP], UB[NP];   // auxiliar
static uint32_t pjAhoraMs = 0;
static bool hayMicPanel = false;

static uint32_t rd32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const uint8_t* p) { return p[0] | (p[1] << 8); }

// Formato: 'P' 1 flags nClips nTextos | clips (17 bytes) | textos (19 bytes + largo)
static bool pjParsear(const uint8_t* d, int n) {
  if (n < 5 || d[0] != 'P' || d[1] != 1) return false;
  int nc = d[3], nt = d[4], o = 5;
  if (nc < 1 || nc > PJ_MAX_CLIPS || nt > PJ_MAX_TEXTOS) return false;
  PjClip c[PJ_MAX_CLIPS];
  for (int i = 0; i < nc; i++) {
    if (o + 17 > n) return false;
    const uint8_t* p = d + o; o += 17;
    c[i] = { (uint8_t)(p[0] % 6), (uint8_t)(p[1] % CANT_ANIMS), rd32(p + 2), p[6], p[7], p[8], p[9], p[10], p[11], p[12], (uint8_t)(p[13] % CANT_TR), rd16(p + 14) };
    if (c[i].dur < 100) c[i].dur = 100; if (c[i].dur > 36000000UL) c[i].dur = 36000000UL;
    if (c[i].vel < 1) c[i].vel = 1; if (c[i].vel > 50) c[i].vel = 50;
    if (c[i].bri > 100) c[i].bri = 100; if (c[i].pal > 8) c[i].pal = 0;
    if (c[i].transMs > 20000) c[i].transMs = 20000;
    if (c[i].transMs > c[i].dur) c[i].transMs = c[i].dur;
  }
  int ntOk = 0;
  for (int i = 0; i < nt; i++) {
    if (o + 19 > n) return false;
    const uint8_t* p = d + o; int largo = p[18]; if (o + 19 + largo > n || largo > 41) return false;
    PjTexto& t = pjT[ntOk];
    t.ini = rd32(p); t.dur = rd32(p + 4); t.col = p[8] % 5; t.r = p[9]; t.g = p[10]; t.b = p[11]; t.modo = p[12] % 4; t.pos = p[13] % 3;
    t.vel = p[14] < 1 ? 1 : p[14] > 50 ? 50 : p[14]; t.fadeMs = rd16(p + 15);
    memcpy(t.txt, p + 19, largo); t.txt[largo] = 0; o += 19 + largo;
    if (!largo || t.dur < 100) continue;
    t.cols = textCols(t.txt); if (t.modo == 1) t.cols = agrandar(t.cols);
    ntOk++;
  }
  memcpy(pjC, c, sizeof(PjClip) * nc); pjNC = nc; pjNT = ntOk; pjLoop = d[2] & 1;
  pjTotal = 0; for (int i = 0; i < nc; i++) pjTotal += pjC[i].dur; if (!pjTotal) pjTotal = 1;
  return true;
}

static uint32_t pjTiempo() {
  uint32_t t = pjPausa ? pjPos : (uint32_t)(millis() - pjT0);
  if (t >= pjTotal) {
    if (pjLoop) { t %= pjTotal; if (!pjPausa) pjT0 = millis() - t; }
    else t = pjTotal - 1;
  }
  return t;
}

void panelProyectoCargar(const uint8_t* d, size_t n) {
  if (n > PJ_MAX_BYTES || !pjParsear(d, n)) return;
  memcpy(pjRaw, d, n); pjLen = n;
}
const uint8_t* panelProyectoDatos(size_t& n) { n = pjLen; return pjRaw; }
bool panelProyectoNuevo() { bool b = pjNuevo; pjNuevo = false; return b; }
void panelProyectoIr(uint32_t ms) { pjPos = ms; pjT0 = millis() - ms; pjSeek = true; }
void panelProyectoPausa(bool p) {
  if (p == pjPausa) return;
  if (p) { pjPos = pjNC ? pjTiempo() : 0; pjPausa = true; } else { pjT0 = millis() - pjPos; pjPausa = false; }
}
uint32_t panelProyectoTiempo() { return pjAhoraMs; }

// Partes que llegan por la característica de dibujo: 'J' offset(2) datos... / 'K' largo(2) ir(4) pausa(1)
static bool pjParte(const uint8_t* d, size_t n) {
  if (d[0] == 'J' && n >= 3) {
    int off = d[1] | (d[2] << 8); int m = n - 3;
    if (off + m <= PJ_MAX_BYTES) memcpy(pjBuf + off, d + 3, m);
    return true;
  }
  if (d[0] == 'K' && n >= 3) {
    int largo = d[1] | (d[2] << 8);
    if (largo <= PJ_MAX_BYTES && pjParsear(pjBuf, largo)) {
      memcpy(pjRaw, pjBuf, largo); pjLen = largo; pjNuevo = true;
      pjActual = -1; pjViejo = -1;
      if (n >= 7) { uint32_t ms = rd32(d + 3); pjPausa = n >= 8 && d[7]; pjPos = ms; pjT0 = millis() - ms; pjSeek = true; }
    }
    return true;
  }
  return false;
}

static int palDe(uint8_t pal) { if (!pal) return -1; int id = pal - 1; return id == P_ARCOIRIS ? -1 : id; }

// Un paso de la animación de un clip (dibuja en R, G, B)
static void pjDibujarClip(const PjClip& c, int kc) {
  palCur = palDe(c.pal);
  switch (c.tipo) {
    case PJ_ANIM: anim(c.anim, kc); break;
    case PJ_DIBUJO: for (int i = 0; i < NP; i++) { R[i] = lienzo[i * 3]; G[i] = lienzo[i * 3 + 1]; B[i] = lienzo[i * 3 + 2]; } break;
    case PJ_RELOJ: relojModoPj = 0; dibujarReloj(kc); relojModoPj = -1; break;
    case PJ_CUENTA: relojModoPj = 1; dibujarReloj(kc); relojModoPj = -1; break;
    case PJ_COLOR: for (int i = 0; i < NP; i++) { R[i] = c.r; G[i] = c.g; B[i] = c.b; } break;
    default: clr(); break;
  }
}
// Animaciones que comparten memoria: si el que se va y el que llega chocan, el que se va queda quieto
static int grupoAnim(const PjClip& c) {
  if (c.tipo != PJ_ANIM) return -100 - c.tipo;
  switch (c.anim) { case A_FUEGOS: case A_CUENTA: case A_BOMBO: return 1000; case A_CONFETI: case A_LLUVIARITMO: return 1001; }
  return c.anim;
}
static void pjEmpezar(int i, bool conTransicion) {
  const PjClip& nuevo = pjC[i];
  bool tr = conTransicion && pjActual >= 0 && nuevo.trans != TR_CORTE && nuevo.transMs > 0;
  if (tr) {
    pjViejo = pjActual; pjKViejo = pjK; pjAccViejo = pjAcc;
    memcpy(VR, R, sizeof(R)); memcpy(VG, G, sizeof(G)); memcpy(VB, B, sizeof(B));
    pjViejoVivo = grupoAnim(pjC[pjViejo]) != grupoAnim(nuevo);
    float bv = pjC[pjViejo].bri / 100.0f;   // por si queda quieto: el último cuadro (sin los textos)
    for (int j = 0; j < NP; j++) { PR[j] = VR[j] * bv; PG[j] = VG[j] * bv; PB[j] = VB[j] * bv; }
  } else pjViejo = -1;
  pjActual = i; pjK = 0; pjAcc = 0;
  if (!tr) clr();
  if (nuevo.tipo == PJ_ANIM) initAnim(nuevo.anim);
  if (nuevo.tipo == PJ_RELOJ || nuevo.tipo == PJ_CUENTA) { cuentaTxt = textCols(textoCuenta); }
  if (!tr) { pjDibujarClip(nuevo, 0); }
}

static inline float suave(float p) { return p * p * (3 - 2 * p); }
static uint32_t hashPx(int i) { uint32_t h = i * 2654435761u; h ^= h >> 13; h *= 0x5bd1e995; return h ^ (h >> 15); }

// Mezcla el cuadro que se va (VR..) con el que llega (R..) según la transición. Resultado en UR..
static void pjTransicion(int tipo, float p, const float* aR, const float* aG, const float* aB) {
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
    int i = y * W + x; float m = 0;   // m = cuánto se ve del nuevo
    float nr = R[i], ng = G[i], nb = B[i], vr = aR[i], vg = aG[i], vb = aB[i];
    switch (tipo) {
      case TR_FUNDIDO: m = p; break;
      case TR_BARRIDO_DER: m = clampf((p * (W + 3) - x), 0, 3) / 3; break;
      case TR_BARRIDO_IZQ: m = clampf((p * (W + 3) - (W - 1 - x)), 0, 3) / 3; break;
      case TR_BARRIDO_ARR: m = clampf((p * (H + 3) - (H - 1 - y)), 0, 3) / 3; break;
      case TR_BARRIDO_ABA: m = clampf((p * (H + 3) - y), 0, 3) / 3; break;
      case TR_CIRCULO: { float rmax = DIST_(0, 0) + 2; m = clampf((p * (rmax + 2) - DIST_(x, y)), 0, 2) / 2; } break;
      case TR_DESLIZAR_IZQ: {   // el nuevo entra por la derecha empujando al viejo
        int off = iround(p * W), sx = x + off;
        if (sx < W) { int j = y * W + sx; nr = vr = aR[j]; ng = vg = aG[j]; nb = vb = aB[j]; }
        else { int j = y * W + sx - W; nr = vr = R[j]; ng = vg = G[j]; nb = vb = B[j]; }
        m = 1; } break;
      case TR_DESLIZAR_ARR: {
        int off = iround(p * H), sy = y + off;
        if (sy < H) { int j = sy * W + x; nr = aR[j]; ng = aG[j]; nb = aB[j]; }
        else { int j = (sy - H) * W + x; nr = R[j]; ng = G[j]; nb = B[j]; }
        m = 1; } break;
      case TR_DISOLVER: m = (hashPx(i) & 1023) / 1023.0f < p ? 1 : 0; break;
      case TR_DESTELLO: {
        if (p < .5f) { float w = p * 2; UR[i] = vr + (255 - vr) * w; UG[i] = vg + (255 - vg) * w; UB[i] = vb + (255 - vb) * w; }
        else { float w = (1 - p) * 2; UR[i] = nr + (255 - nr) * w; UG[i] = ng + (255 - ng) * w; UB[i] = nb + (255 - nb) * w; }
        continue; }
      case TR_NEGRO: {
        if (p < .5f) { float w = 1 - p * 2; UR[i] = vr * w; UG[i] = vg * w; UB[i] = vb * w; }
        else { float w = p * 2 - 1; UR[i] = nr * w; UG[i] = ng * w; UB[i] = nb * w; }
        continue; }
      default: m = 1; break;
    }
    UR[i] = vr + (nr - vr) * m; UG[i] = vg + (ng - vg) * m; UB[i] = vb + (nb - vb) * m;
  }
}

// Texto encima (en R..): todas las variantes, con aparición/desaparición
static void pjDibujarTexto(PjTexto& t, uint32_t dentro) {
  float kk = dentro * .018f * t.vel / 10.0f;
  int alto = t.modo == 1 ? 14 : 7;
  int y0 = t.pos == 0 ? (t.modo == 1 ? 0 : 1) : t.pos == 2 ? H - alto - (t.modo == 1 ? 0 : 1) : (H - alto) / 2;
  C3 fijo = c3(t.r, t.g, t.b);
  auto col = [&](int x, int y, int si) -> C3 {
    switch (t.col) {
      case 0: return t.modo == 2 ? pc_((y + si) * 9 + kk * 3, 55) : pc_((x + si) * 9 + kk * 3, 55);
      case 1: return gold(x, y, kk);
      case 2: return c3(255, 60 + ((y - y0 + 14) % 7) * 30, 40);
      case 3: return fijo;
      default: return hsl((x + si) * 18.0f + kk * 6, 100, 55);
    } };
  if (t.modo == 2) { drawVertical(t.txt, kk * .5f, col, true); return; }
  if (t.modo == 3) {   // quieto y centrado (si entra); si no entra, pasa
    int w = strW7(t.txt);
    if (w <= W) {
      memcpy(UR, R, sizeof(R)); memcpy(UG, G, sizeof(G)); memcpy(UB, B, sizeof(B));
      clr(); str7(t.txt, (W - w) / 2, y0, [](int, int) { return c3(255, 255, 255); });
      for (int i = 0; i < NP; i++) M[i] = R[i] > 0 ? 1 : 0;
      memcpy(R, UR, sizeof(R)); memcpy(G, UG, sizeof(G)); memcpy(B, UB, sizeof(B));
      blendMask(col, true, 0); return;
    }
    // ¿dos palabras que entran en dos renglones?
    const char* sp = strchr(t.txt, ' ');
    if (sp && t.modo == 3) {
      char a[42], b[42]; int la = sp - t.txt; memcpy(a, t.txt, la); a[la] = 0; strcpy(b, sp + 1);
      if (strW7(a) <= W && strW7(b) <= W && !strchr(b, ' ')) {
        memcpy(UR, R, sizeof(R)); memcpy(UG, G, sizeof(G)); memcpy(UB, B, sizeof(B));
        clr(); int ya = (H - 16) / 2; str7(a, (W - strW7(a)) / 2, ya, [](int, int) { return c3(255, 255, 255); });
        str7(b, (W - strW7(b)) / 2, ya + 9, [](int, int) { return c3(255, 255, 255); });
        for (int i = 0; i < NP; i++) M[i] = R[i] > 0 ? 1 : 0;
        memcpy(R, UR, sizeof(R)); memcpy(G, UG, sizeof(G)); memcpy(B, UB, sizeof(B));
        blendMask(col, true, 0); return;
      }
    }
  }
  drawScroll(t.cols, kk * .5f, y0, col, true, alto);
}


static void pjPaso() {
  if (!pjNC) { clr(); memcpy(UR, R, sizeof(R)); memcpy(UG, G, sizeof(G)); memcpy(UB, B, sizeof(B)); return; }
  uint32_t t = pjTiempo(); pjAhoraMs = t;
  // ¿qué clip toca?
  uint32_t ac = 0; int i = 0;
  for (; i < pjNC - 1; i++) { if (t < ac + pjC[i].dur) break; ac += pjC[i].dur; }
  if (i != pjActual || pjSeek) {
    bool natural = !pjSeek && pjActual >= 0 && (i == pjActual + 1 || (i == 0 && pjActual == pjNC - 1));
    pjSeek = false; pjEmpezar(i, natural);
  }
  pjDesde = ac;
  const PjClip& c = pjC[pjActual];
  uint32_t dentro = t - pjDesde;
  // Avanzar la animación del clip actual a su velocidad
  if (!pjPausa) {
    pjAcc += c.vel / 10.0f; int n = 0;
    while (pjAcc >= 1 && n < 6) { pjAcc -= 1; n++; pjK++; pjDibujarClip(c, pjK); }
    if (pjAcc > 6) pjAcc = 0;
  }
  float bri = c.bri / 100.0f;
  // Transición de entrada
  bool enTr = pjViejo >= 0 && c.transMs > 0 && dentro < c.transMs;
  if (enTr) {
    const PjClip& v = pjC[pjViejo];
    float p = suave(clampf(dentro / (float)c.transMs, 0, 1));
    if (pjViejoVivo) {
      memcpy(SR, R, sizeof(R)); memcpy(SG, G, sizeof(G)); memcpy(SB, B, sizeof(B));
      memcpy(R, VR, sizeof(R)); memcpy(G, VG, sizeof(G)); memcpy(B, VB, sizeof(B));
      if (!pjPausa) { pjAccViejo += v.vel / 10.0f; int n = 0; while (pjAccViejo >= 1 && n < 6) { pjAccViejo -= 1; n++; pjKViejo++; pjDibujarClip(v, pjKViejo); } }
      memcpy(VR, R, sizeof(R)); memcpy(VG, G, sizeof(G)); memcpy(VB, B, sizeof(B));
      float bv = v.bri / 100.0f;
      for (int j = 0; j < NP; j++) { PR[j] = VR[j] * bv; PG[j] = VG[j] * bv; PB[j] = VB[j] * bv; }
      memcpy(R, SR, sizeof(R)); memcpy(G, SG, sizeof(G)); memcpy(B, SB, sizeof(B));
    }
    // el nuevo con su brillo
    memcpy(SR, R, sizeof(R)); memcpy(SG, G, sizeof(G)); memcpy(SB, B, sizeof(B));
    for (int j = 0; j < NP; j++) { R[j] *= bri; G[j] *= bri; B[j] *= bri; }
    pjTransicion(c.trans, p, PR, PG, PB);
    memcpy(R, SR, sizeof(R)); memcpy(G, SG, sizeof(G)); memcpy(B, SB, sizeof(B));
    palCur = palDe(c.pal);
  } else {
    if (pjViejo >= 0 && dentro >= c.transMs) pjViejo = -1;
    for (int j = 0; j < NP; j++) { UR[j] = R[j] * bri; UG[j] = G[j] * bri; UB[j] = B[j] * bri; }
  }
  palCur = palDe(c.pal);
  // Textos encima: se dibujan sobre una copia (el estado de la animación no se toca)
  memcpy(SR, R, sizeof(R)); memcpy(SG, G, sizeof(G)); memcpy(SB, B, sizeof(B));
  memcpy(R, UR, sizeof(R)); memcpy(G, UG, sizeof(G)); memcpy(B, UB, sizeof(B));
  for (int j = 0; j < pjNT; j++) {
    PjTexto& tx = pjT[j];
    if (t < tx.ini || t >= tx.ini + tx.dur) continue;
    uint32_t d = t - tx.ini; float a = 1;
    if (tx.fadeMs) a = clampf(fminf(d, tx.dur - d) / (float)tx.fadeMs, 0, 1);
    static float pr[NP], pg[NP], pb[NP];
    if (a < 1) { memcpy(pr, R, sizeof(R)); memcpy(pg, G, sizeof(G)); memcpy(pb, B, sizeof(B)); }
    pjDibujarTexto(tx, d);
    if (a < 1) for (int q = 0; q < NP; q++) { R[q] = pr[q] + (R[q] - pr[q]) * a; G[q] = pg[q] + (G[q] - pg[q]) * a; B[q] = pb[q] + (B[q] - pb[q]) * a; }
  }
  memcpy(UR, R, sizeof(R)); memcpy(UG, G, sizeof(G)); memcpy(UB, B, sizeof(B));
  memcpy(R, SR, sizeof(R)); memcpy(G, SG, sizeof(G)); memcpy(B, SB, sizeof(B));
}
bool pjUsaMic() {
  for (int i = 0; i < pjNC; i++) if (pjC[i].mus || (pjC[i].tipo == PJ_ANIM && pjC[i].anim >= A_ESPECTRO)) return true;
  return false;
}

// ================= Rotación de animaciones =================
static unsigned long rotDesde = 0; static bool cambioSolo = false;
bool panelCambioSolo() { bool c = cambioSolo; cambioSolo = false; return c; }

static void step() {
  k++;
  if (escena.tipo == ESC_PROYECTO) {
    memcpy(LR, OR_, sizeof(LR)); memcpy(LG, OG_, sizeof(LG)); memcpy(LB, OB_, sizeof(LB));
    pjPaso();
    memcpy(OR_, UR, sizeof(OR_)); memcpy(OG_, UG, sizeof(OG_)); memcpy(OB_, UB, sizeof(OB_));
    return;
  }
  if (escena.tipo == ESC_JUEGO) gameStep();
  else if (escena.tipo == ESC_DIBUJO) { for (int i = 0; i < NP; i++) { R[i] = lienzo[i * 3]; G[i] = lienzo[i * 3 + 1]; B[i] = lienzo[i * 3 + 2]; } }
  else if (escena.tipo == ESC_RELOJ) dibujarReloj(k);
  else {
    if (item->a >= 0) anim(item->a, k); else drawText(k);
    if (escena.tipo == ESC_FIESTA && k >= dur && !waitBeat) {
      if (musicOn && !beat) waitBeat = true;
      else { idxF++; const Fiesta& f = fiestaActual(); start(&f.it[idxF % f.n], true, true); }
    }
  }
  memcpy(LR, OR_, sizeof(LR)); memcpy(LG, OG_, sizeof(LG)); memcpy(LB, OB_, sizeof(LB));
  float a = xf > 0 ? xf / 24.0f : 0; if (xf > 0) xf--;
  for (int i = 0; i < NP; i++) { OR_[i] = R[i] * (1 - a) + PR[i] * a; OG_[i] = G[i] * (1 - a) + PG[i] * a; OB_[i] = B[i] * (1 - a) + PB[i] * a; }
}

void panelArrancar() {
  static bool primera = true;
  if (primera) { primera = false; prepararTablas(); mkStars(); OVT_FIN = textCols("FIN DEL JUEGO"); OVT_REC = textCols("NUEVO RECORD!"); YA = textCols("YA!"); }
  if (escena.fiesta > FIESTA_PROPIA) escena.fiesta = 0;
  if (escena.anim >= CANT_ANIMS) escena.anim = 0;
  if (escena.juego >= CANT_JUEGOS) escena.juego = 0;
  switch (escena.tipo) {
    case ESC_FIESTA: { idxF = 0; const Fiesta& f = fiestaActual(); start(&f.it[0], true, false); } break;
    case ESC_MENSAJE: itemPropio = { -1, textoPanel, 0, escena.txtCol, escena.txtFondo, 0, 0, 0 }; start(&itemPropio, false, false); break;
    case ESC_ANIM: itemPropio = { (int8_t)escena.anim, nullptr, 0, 0, 0, 0, 0, 0 }; start(&itemPropio, false, false); break;
    case ESC_JUEGO: startGame(); break;
    case ESC_DIBUJO: case ESC_RELOJ: snapshot(); k = 0; palCur = escena.paleta ? (escena.paleta - 1 == P_ARCOIRIS ? -1 : escena.paleta - 1) : -1;
      cuentaTxt = textCols(textoCuenta); fwP.clear(); fwR.clear(); break;
    case ESC_PROYECTO: snapshot(); xf = 0; k = 0; pjActual = -1; pjViejo = -1; pjSeek = true; cuentaTxt = textCols(textoCuenta); break;
  }
  rotDesde = millis();
}

static float acc = 0, beatPeriodo = 480;
static unsigned long tGolpe = 0, tPrev = 0;

void panelTick(unsigned long ahora, bool golpe, bool hayMic, const float* bandas, float velocidad, uint8_t r, uint8_t g, uint8_t b) {
  if (r != colR || g != colG || b != colB) { colR = r; colG = g; colB = b; if (item && item->a < 0 && item->col == TC_FIJO && !(item->fr | item->fg | item->fb)) tFc = c3(r, g, b); }
  hayMicPanel = hayMic;
  musicOn = (escena.tipo == ESC_PROYECTO ? (pjActual >= 0 && pjActual < pjNC && pjC[pjActual].mus) : escena.musica) && hayMic; bandasMic = bandas;
  beat = false;
  if (golpe) {
    if (tGolpe) { float d = ahora - tGolpe; if (d > 250 && d < 1200) beatPeriodo = beatPeriodo * .8f + d * .2f; }
    tGolpe = ahora; beat = true;
  }
  phase = musicOn ? fminf(1, (ahora - tGolpe) / beatPeriodo) : 0;
  if (waitBeat && beat && escena.tipo == ESC_FIESTA) { waitBeat = false; idxF++; const Fiesta& f = fiestaActual(); start(&f.it[idxF % f.n], true, true); }
  if (escena.tipo == ESC_ANIM && rotacionMs && ahora - rotDesde >= rotacionMs) {
    rotDesde = ahora; escena.anim = (escena.anim + 1) % CANT_ANIMS;
    itemPropio = { (int8_t)escena.anim, nullptr, 0, 0, 0, 0, 0, 0 }; start(&itemPropio, false, true); cambioSolo = true;
    if (rotacionMs < 3000) xf = min(xf, max(3, (int)(rotacionMs / 120)));   // si cambian muy rápido, el fundido es más corto
  }
  if (!tPrev) tPrev = ahora;
  float pasos = (ahora - tPrev) / 55.0f; tPrev = ahora;
  if (escena.tipo == ESC_BASICO) {   // modo Básico: el panel solo dibuja el Año Nuevo (si toca)
    acc += pasos; bool paso = acc >= 1; if (paso) acc = 0;
    if (paso) { clr(); memcpy(OR_, R, sizeof(R)); memcpy(OG_, G, sizeof(G)); memcpy(OB_, B, sizeof(B)); }
    fraccion = 1; anioNuevo(paso); return;
  }
  acc += pasos * (escena.tipo == ESC_JUEGO || escena.tipo == ESC_PROYECTO ? 1.0f : velocidad);
  int n = 0; bool primero = true;
  while (acc >= 1 && n < 4) { acc -= 1; n++; step(); if (primero) { primero = false; beat = false; } }   // el golpe cuenta en un solo paso
  if (acc > 4) acc = 0;
  // Las animaciones avanzan ~18 pasos por segundo (como el simulador); entre paso y paso se
  // interpola, así la matriz se refresca a ~60 cuadros por segundo y el movimiento es fluido.
  // Los juegos no se interpolan (se verían borrosos).
  fraccion = escena.tipo == ESC_JUEGO || escena.tipo == ESC_DIBUJO ? 1.0f : clampf(acc, 0, 1);
  anioNuevo(n > 0);
}

float panelPixel(int x, int y, uint8_t& r, uint8_t& g, uint8_t& b) {
  int i = y * W + x; float f = fraccion, e = 1 - f;
  r = (uint8_t)clampf(OR_[i] * f + LR[i] * e, 0, 255); g = (uint8_t)clampf(OG_[i] * f + LG[i] * e, 0, 255); b = (uint8_t)clampf(OB_[i] * f + LB[i] * e, 0, 255);
  return 1;
}
float panelFactorMusica() { return musicOn && escena.tipo != ESC_JUEGO ? .72f + .28f * expf(-phase * 5) : 1.0f; }

void panelEstado(char* buf, size_t n) {
  Juego* g = juegoActual();
  int it = 0; if (escena.tipo == ESC_FIESTA) { const Fiesta& f = fiestaActual(); it = idxF % f.n; }
  if (escena.tipo == ESC_PROYECTO) it = pjActual < 0 ? 0 : pjActual;
  snprintf(buf, n, "es=%d;fi=%d;it=%d;gs=%d;pts=%d;rec=%d;pjt=%lu;pjz=%d;nyr=%ld", escena.tipo, escena.fiesta, it, gs, escena.tipo == ESC_JUEGO ? g->score : 0, records[escena.juego % CANT_JUEGOS],
           (unsigned long)(escena.tipo == ESC_PROYECTO ? pjAhoraMs : 0), pjPausa ? 1 : 0, panelAnioNuevoFalta());
}

bool panelNecesitaMic() {
  if (escena.tipo == ESC_PROYECTO) return pjUsaMic();
  if (escena.musica) return true;
  if (escena.tipo == ESC_ANIM && escena.anim >= A_ESPECTRO) return true;
  return (escena.tipo == ESC_FIESTA || escena.tipo == ESC_ANIM) && item && item->a >= A_ESPECTRO;
}

// Cuántas veces pasó entero el texto que se está mostrando (para los mensajes de los invitados)
int panelVueltasTexto() { return item && item->a < 0 ? (int)(k / tPasos) : 0; }
void panelJuegoInfo(int& estadoJuego, int& puntos, int& record) {
  Juego* g = juegoActual();
  estadoJuego = escena.tipo == ESC_JUEGO ? gs : 0;
  puntos = escena.tipo == ESC_JUEGO ? g->score : 0;
  record = records[escena.juego % CANT_JUEGOS];
}
int panelCantJuegos() { return CANT_JUEGOS; }
