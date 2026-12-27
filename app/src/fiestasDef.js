// Las fiestas que vienen con la matriz (copiadas de panel.cpp: FI_EST, FI_SPACE, ...) para poder
// abrirlas en el Editor y cambiarlas. Si cambiás una fiesta en panel.cpp, cambiala acá también.
import { clipNuevo, textoNuevo, proyectoNuevo } from './Editor';

// Paletas (P_* de panel.cpp) -> número de paleta del editor (0 = automática, 1.. = P_* + 1)
const P = { ARCOIRIS: 1, NEON: 2, OCEANO: 3, DORADO: 4, LUNA: 5, FUEGO: 6, PROMO: 7, ACIDO: 8 };
// Animaciones (A_* de panel.cpp)
const A = {
  FUEGO: 0, AURORA: 1, NEVADA: 2, MATRIX: 3, PLASMA: 4, LAVA: 5, VORTICE: 6, CALEIDO: 7, GOTAS: 8, ESTRELLAS: 9,
  FUEGOS: 10, CONFETI: 11, PULSO: 12, CORAZON: 13, ECUALIZADOR: 14, ONDAS: 15, LUNA: 16, ADN: 17, VIDA: 18, OJOS: 19,
  EMOJI: 20, GLITCH: 21, PACMAN: 22, CUENTA: 23, CARGA: 24, MASCARA: 25, INVASORES: 26, MOLINO: 27, DISCO: 28, ARCOIRIS: 29, BIRRETE: 30,
};
// Texto: color (TC_*) y fondo (BG_*) de panel.cpp
const TC = { PALETA: 0, DORADO: 1, FUEGO: 2, FIJO: 3 };
const BG = { NEGRO: 0, ESTRELLAS: 1, PLASMA: 2, FUEGO: 3, AURORA: 4, ECUALIZADOR: 5 };
const an = (id, seg) => ({ a: id, seg });
const tx = (t, col, bg, color) => ({ t, col, bg, color });

export const FIESTAS_DEF = [
  { pal: P.PROMO, items: [an(A.BIRRETE, 7), tx('PROMO 2026', TC.PALETA, BG.PLASMA), an(A.CONFETI, 6), an(A.ECUALIZADOR, 7), tx('EGRESADOS', TC.PALETA, BG.ESTRELLAS), an(A.PULSO, 6)] },
  { pal: P.NEON, items: [an(A.ESTRELLAS, 6), an(A.INVASORES, 9), tx('SPACELAND', TC.PALETA, BG.ESTRELLAS), an(A.VORTICE, 6), an(A.MATRIX, 6)] },
  { pal: P.LUNA, items: [an(A.LUNA, 8), an(A.AURORA, 8), tx('FULL MOON', TC.FIJO, BG.AURORA, '#DCDCFF'), an(A.NEVADA, 8), an(A.ONDAS, 6)] },
  { pal: P.DORADO, items: [an(A.MASCARA, 8), an(A.CALEIDO, 7), tx('VENECIANA', TC.DORADO, BG.NEGRO), an(A.DISCO, 6)] },
  { pal: P.ARCOIRIS, items: [an(A.OJOS, 7), tx('ADIVINA DE QUE ESTOY DISFRAZADO', TC.PALETA, BG.NEGRO), an(A.PACMAN, 7), an(A.EMOJI, 8)] },
  { pal: P.FUEGO, items: [an(A.CUENTA, 22), an(A.FUEGOS, 8), tx('FELIZ 2027', TC.DORADO, BG.FUEGO), an(A.CONFETI, 6), an(A.PULSO, 6)] },
  { pal: P.OCEANO, items: [an(A.MOLINO, 8), tx('MOULIN BLEU', TC.PALETA, BG.PLASMA), an(A.GOTAS, 7), an(A.DISCO, 6)] },
  { pal: P.ACIDO, items: [an(A.GLITCH, 7), tx('ERROR 404: SUE^O NO ENCONTRADO', TC.FIJO, BG.NEGRO, '#FF2828'), an(A.VIDA, 9), an(A.CARGA, 9), an(A.LAVA, 7)] },
];

// Cuánto tarda un texto en pasar una vez (igual que la fiesta: ~9 columnas por segundo, ~6 columnas por letra)
const durTexto = (t) => Math.round(((t.length * 6 + 15) * 2 / 18) * 1000);

// Fondo del texto -> bloque del editor
const fondo = (bg, pal) => {
  if (bg === BG.NEGRO) return { ...clipNuevo(0), tipo: 5 };
  if (bg === BG.ESTRELLAS) return { ...clipNuevo(A.ESTRELLAS), bri: 45, vel: 6, pal };
  const anim = { [BG.PLASMA]: A.PLASMA, [BG.FUEGO]: A.FUEGO, [BG.AURORA]: A.AURORA, [BG.ECUALIZADOR]: A.ECUALIZADOR }[bg];
  return { ...clipNuevo(anim), bri: bg === BG.AURORA ? 100 : 55, pal };
};

// Fiesta i -> proyecto del editor (bloques con transición de fundido, textos encima del fondo)
export const fiestaAProyecto = (i, nombre) => {
  const def = FIESTAS_DEF[i];
  const p = proyectoNuevo(nombre);
  p.clips = []; p.textos = []; p.loop = 1; p.fiesta = i;
  let t = 0;
  def.items.forEach((it, k) => {
    const trans = k === 0 ? { trans: 1, transMs: 800 } : { trans: 1, transMs: 800 };
    if (it.a != null) {
      const c = { ...clipNuevo(it.a), dur: it.seg * 1000, pal: def.pal, ...trans };
      p.clips.push(c); t += c.dur;
    } else {
      const dur = durTexto(it.t);
      p.clips.push({ ...fondo(it.bg, def.pal), dur, ...trans });
      p.textos.push({ ...textoNuevo(t + 300, it.t), dur: Math.max(1500, dur - 600), col: it.col, color: it.color || '#FFFFFF', fade: 250 });
      t += dur;
    }
  });
  return p;
};
