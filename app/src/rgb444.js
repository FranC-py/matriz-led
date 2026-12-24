// Cuadros de 15x20 en RGB444 (2 pixeles cada 3 bytes), igual que el firmware
export const W = 15, H = 20, N = W * H;

export const decodificar = (b, desde = 1) => {
  const px = new Uint8Array(N * 3);
  for (let p = 0; p < N; p += 2) {
    const q = desde + (p / 2) * 3;
    if (q + 2 >= b.length + 1) break;
    px[p * 3] = (b[q] >> 4) * 17; px[p * 3 + 1] = (b[q] & 15) * 17; px[p * 3 + 2] = (b[q + 1] >> 4) * 17;
    if (p + 1 < N) { px[p * 3 + 3] = (b[q + 1] & 15) * 17; px[p * 3 + 4] = (b[q + 2] >> 4) * 17; px[p * 3 + 5] = (b[q + 2] & 15) * 17; }
  }
  return px;
};

export const codificar = (px) => {   // px: 900 bytes RGB -> 'F' + 450 bytes
  const b = new Uint8Array(1 + N * 3 / 2);
  b[0] = 70;   // 'F'
  const c = (i) => px[i] >> 4;
  for (let p = 0; p < N; p += 2) {
    const q = 1 + (p / 2) * 3;
    b[q] = (c(p * 3) << 4) | c(p * 3 + 1);
    b[q + 1] = (c(p * 3 + 2) << 4) | (p + 1 < N ? c(p * 3 + 3) : 0);
    b[q + 2] = p + 1 < N ? (c(p * 3 + 4) << 4) | c(p * 3 + 5) : 0;
  }
  return b;
};

// Pixeles sueltos: 'P' + [índice (2 bytes), R4G4, B4] por pixel
export const pixeles = (lista) => {
  const b = new Uint8Array(1 + lista.length * 4);
  b[0] = 80;   // 'P'
  lista.forEach(([i, r, g, bl], j) => { const o = 1 + j * 4; b[o] = i & 255; b[o + 1] = i >> 8; b[o + 2] = ((r >> 4) << 4) | (g >> 4); b[o + 3] = (bl >> 4) << 4; });
  return b;
};

export const aHex = (px) => Array.from(px, (v) => (v >> 4).toString(16)).join('');           // 900 caracteres
export const deHex = (s) => Uint8Array.from(s, (c) => parseInt(c, 16) * 17);
