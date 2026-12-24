// Catálogo del panel (mismo orden que el firmware: panel.cpp)

export const ESC = { BASICO: 0, FIESTA: 1, MENSAJE: 2, ANIM: 3, JUEGO: 4, DIBUJO: 5, RELOJ: 6 };

export const PESTANAS = [
  [ESC.BASICO, '⚙️ Básico'], [ESC.FIESTA, '🎉 Fiestas'], [ESC.MENSAJE, '💬 Mensajes'], [ESC.ANIM, '✨ Animaciones'],
  [ESC.JUEGO, '🎮 Juegos'], [ESC.DIBUJO, '🎨 Dibujo'], [ESC.RELOJ, '⏰ Reloj'],
];

// [nombre, ícono, nombres de lo que va pasando]
export const FIESTAS = [
  ['Estudiantil', '🎓', ['Birrete', '"PROMO 2026"', 'Confeti', 'Ecualizador', '"EGRESADOS"', 'Pulso de anillos']],
  ['Spaceland', '🚀', ['Viaje estelar', 'Space invaders', '"SPACELAND"', 'Vórtice', 'Lluvia Matrix']],
  ['Full Moon', '🌕', ['Luna llena', 'Aurora austral', '"FULL MOON"', 'Nevada en Bariloche', 'Ondas']],
  ['Veneciana', '🎭', ['Máscara veneciana', 'Caleidoscopio', '"VENECIANA"', 'Bola de espejos']],
  ['Disfraces', '🤡', ['Ojos que miran', '"ADIVINÁ DE QUÉ ESTOY DISFRAZADO"', 'Pac-Man', 'Emoji']],
  ['Reveillon', '🎆', ['Cuenta regresiva', 'Fuegos artificiales', '"FELIZ 2027"', 'Confeti', 'Pulso de anillos']],
  ['Moulin Bleu', '💙', ['Molino', '"MOULIN BLEU"', 'Gotas de lluvia', 'Bola de espejos']],
  ['Bizarra', '👾', ['Glitch', '"ERROR 404: SUEÑO NO ENCONTRADO"', 'Juego de la vida', 'Cargando fiesta', 'Lámpara de lava']],
];

export const ANIMS = [
  ['Fuego', '🔥'], ['Aurora austral', '🌌'], ['Nevada en Bariloche', '🏔️'], ['Lluvia Matrix', '💚'], ['Plasma', '🟣'],
  ['Lámpara de lava', '🫠'], ['Vórtice', '🌀'], ['Caleidoscopio', '🔮'], ['Gotas de lluvia', '💧'], ['Viaje estelar', '✨'],
  ['Fuegos artificiales', '🎆'], ['Confeti', '🎊'], ['Pulso de anillos', '⭕'], ['Corazón latiendo', '❤️'], ['Ecualizador', '📊'],
  ['Ondas', '🌊'], ['Luna llena', '🌕'], ['ADN', '🧬'], ['Juego de la vida', '🦠'], ['Ojos que miran', '👀'],
  ['Emoji', '😀'], ['Glitch', '📺'], ['Pac-Man', '🟡'], ['Cuenta regresiva', '⏳'], ['Cargando fiesta', '⏯️'],
  ['Máscara veneciana', '🎭'], ['Space invaders', '👾'], ['Molino', '🌬️'], ['Bola de espejos', '🪩'], ['Arcoíris', '🌈'],
  ['Birrete', '🎓'],
  // Reaccionan a la música con el micrófono (firmware 1.8+)
  ['Espectro circular', '🎤'], ['Explosión al bombo', '💥'], ['Barras espejo', '🎚️'], ['Tormenta de ritmo', '⛈️'],
];
export const PRIMERA_MUSICAL = 31;
export const ROTACION = [[0, 'No'], [10, '10 s'], [30, '30 s'], [60, '1 min'], [120, '2 min']];
export const MODOS_TEXTO = [[0, 'Normal'], [1, 'Grande'], [2, 'Vertical']];

// [nombre, ícono, cómo se juega]
export const JUEGOS = [
  ['Tetris', '🧱', '◀ ▶ mover · ▲ rotar · ▼ bajar · A soltar'],
  ['Dino', '🦖', '▲ o A para saltar'],
  ['Snake', '🐍', 'Flechas para doblar · el borde mata'],
  ['Pong', '🏓', '◀ ▶ mové tu paleta celeste · ganá 5 antes que la máquina'],
  ['Flappy', '🐤', '▲ o A para aletear'],
  ['Breakout', '🧨', '◀ ▶ mover la paleta · rompé todos los ladrillos'],
  ['Invasores', '👽', '◀ ▶ mover · ▲ o A disparar'],
  ['Carrera', '🏎️', '◀ ▶ cambiar de carril'],
  ['Stacker', '🗼', 'A o ▲ para frenar la fila · llegá arriba de todo'],
  ['Simón', '🟩', 'Repetí la secuencia con las flechas'],
];

export const PALETAS = [
  [0, 'Automática'], [1, 'Arcoíris'], [2, 'Neón'], [3, 'Océano'], [4, 'Dorado'], [5, 'Luna'], [6, 'Fuego'], [7, 'Promo'], [8, 'Ácido'],
];

export const COLORES_TEXTO = [[0, 'Paleta'], [1, 'Dorado'], [2, 'Fuego'], [3, 'Color fijo']];
export const FONDOS = [[0, 'Negro'], [1, 'Estrellas'], [2, 'Plasma'], [3, 'Fuego'], [4, 'Aurora'], [5, 'Ecualizador']];

export const RAPIDOS = [
  'MODO FIESTA ON', 'BARILOCHE 2026', 'PROMO 2026', 'SEGUÍ BAILANDO', 'SACAME UNA FOTO', 'NO DORMÍ NADA',
  'HOLA :)', '<3 <3 <3', 'FELIZ 2027', '+1', '¿Y VOS?',
];

// Deja el texto como lo dibuja la matriz: mayúsculas, sin tildes, Ñ como "^", corazón "<3" como "*"
const PERMITIDOS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !?.:-+()*,/^';
export const normalizarTexto = (s) => {
  let t = (s || '').toUpperCase().replace(/<3/g, '*').replace(/Ñ/g, '^')
    .normalize('NFD').replace(/[\u0300-\u036f]/g, '').replace(/[¡¿]/g, '');
  t = [...t].filter((c) => PERMITIDOS.includes(c)).join('');
  return t.slice(0, 40);
};

export const ESTADO_JUEGO = ['demo: tocá un botón para jugar', '¡preparate!', 'jugando', 'fin del juego · tocá un botón para jugar de nuevo'];
