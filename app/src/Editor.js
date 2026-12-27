// Editor tipo video: línea de tiempo con dos pistas (FONDO y TEXTO) que se arma acá y corre en la matriz.
// - Fondo: bloques uno detrás del otro (animación, dibujo, reloj, color...) con transición de entrada.
// - Texto: mensajes encima, cada uno con su momento de inicio y su duración.
// Todo se arrastra: estirar el borde cambia la duración, el borde rayado es la transición, mover cambia el orden.
// La vista previa es la matriz de verdad (se ve en vivo arriba).
import React, { useState, useRef, useEffect, useMemo, useCallback } from 'react';
import {
  View, Text, TouchableOpacity, TextInput, StyleSheet, Modal, ScrollView, PanResponder, Vibration, Alert, Dimensions, StatusBar,
} from 'react-native';
import Pantalla, { pausaAlScrollear, pausarPantalla } from './Pantalla';
import Deslizador from './Deslizador';
import { ANIMS, PALETAS, normalizarTexto, PRIMERA_MUSICAL } from './panel';
import { enviarProyecto, enviarConfig } from './ble';

export const ESC_PROYECTO = 7;
const MAX_CLIPS = 40, MAX_TEXTOS = 20;
const tocar = (ms = 8) => { try { Vibration.vibrate(ms); } catch (e) {} };

export const TIPOS = [[0, '✨', 'Animación'], [1, '🎨', 'Dibujo'], [2, '⏰', 'Reloj'], [3, '⏳', 'Cuenta'], [4, '🟪', 'Color'], [5, '⬛', 'Negro']];
export const TRANSICIONES = [
  [0, '✂️', 'Corte'], [1, '🌫️', 'Fundido'], [2, '➡️', 'Barrido →'], [3, '⬅️', 'Barrido ←'], [4, '⬆️', 'Barrido ↑'], [5, '⬇️', 'Barrido ↓'],
  [6, '⭕', 'Círculo'], [7, '⏪', 'Deslizar'], [8, '⏫', 'Subir'], [9, '✨', 'Disolver'], [10, '⚡', 'Destello'], [11, '⚫', 'Por negro'],
];
const COLORES_TXT = [[0, '🌈', 'Paleta'], [4, '🦄', 'Arcoíris'], [1, '🥇', 'Dorado'], [2, '🔥', 'Fuego'], [3, '🎯', 'Color fijo']];
const MODOS = [[0, 'Pasa'], [1, 'Grande'], [2, 'Vertical'], [3, 'Quieto']];
const POSICIONES = [[0, 'Arriba'], [1, 'Centro'], [2, 'Abajo']];
const MUESTRAS = ['#FFFFFF', '#FF2D95', '#22D3EE', '#4ADE80', '#FDE047', '#F97316', '#F43F5E', '#A855F7', '#3B82F6', '#00FFAA'];

const hex = (h) => { const n = parseInt(h.slice(1), 16); return [(n >> 16) & 255, (n >> 8) & 255, n & 255]; };
const aHex = (r, g, b) => `#${[r, g, b].map((v) => v.toString(16).padStart(2, '0')).join('')}`.toUpperCase();
const uid = () => Math.random().toString(36).slice(2, 9);

// ---------- Tiempo ----------
export const fmt = (ms, preciso = true) => {
  const s = ms / 1000;
  if (s < 60) return preciso && s < 10 && Math.round(s * 10) % 10 ? `${s.toFixed(1).replace('.', ',')} s` : `${Math.round(s)} s`;
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), sg = Math.round(s % 60);
  if (h) return `${h} h ${String(m).padStart(2, '0')}`;
  return sg ? `${m}:${String(sg).padStart(2, '0')}` : `${m} min`;
};
const reloj = (ms) => {
  const t = Math.max(0, ms) / 1000, h = Math.floor(t / 3600), m = Math.floor((t % 3600) / 60), s = Math.floor(t % 60), d = Math.floor((t * 10) % 10);
  return `${h ? `${h}:${String(m).padStart(2, '0')}` : m}:${String(s).padStart(2, '0')},${d}`;
};
const pasoSnap = (pps) => (pps >= 120 ? 100 : pps >= 40 ? 250 : pps >= 12 ? 1000 : pps >= 3 ? 5000 : pps >= .5 ? 30000 : 60000);
const snap = (ms, pps) => { const p = pasoSnap(pps); return Math.round(ms / p) * p; };

// ---------- Proyecto ----------
export const clipNuevo = (anim = 4) => ({ id: uid(), tipo: 0, anim, dur: 5000, vel: 10, bri: 100, pal: 0, mus: 0, color: '#FF2D95', trans: 1, transMs: 600 });
export const textoNuevo = (ini = 0, txt = 'HOLA') => ({ id: uid(), ini, dur: 4000, txt, col: 0, color: '#FFFFFF', modo: 0, pos: 1, vel: 10, fade: 300 });
export const proyectoNuevo = (nombre = 'Mi show') => ({
  id: uid(), nombre, loop: 1,
  clips: [{ ...clipNuevo(4), dur: 8000, trans: 0, transMs: 0 }, { ...clipNuevo(10), dur: 6000, trans: 6, transMs: 900 }, { ...clipNuevo(11), dur: 6000, trans: 2, transMs: 700 }],
  textos: [{ ...textoNuevo(1000, 'BARILOCHE 2026'), dur: 9000 }],
});
export const duracionTotal = (p) => Math.max(100, p.clips.reduce((a, c) => a + c.dur, 0));

// Formato binario (igual que panel.cpp): 'P' 1 flags nClips nTextos | clips de 17 bytes | textos de 19 + largo
export const serializar = (p) => {
  const out = [];
  const u8 = (v) => out.push(v & 255), u16 = (v) => { u8(v); u8(v >> 8); }, u32 = (v) => { u16(v & 65535); u16(Math.floor(v / 65536)); };
  const clips = p.clips.slice(0, MAX_CLIPS), textos = p.textos.filter((t) => normalizarTexto(t.txt)).slice(0, MAX_TEXTOS);
  u8(80); u8(1); u8(p.loop ? 1 : 0); u8(clips.length); u8(textos.length);
  for (const c of clips) {
    const [r, g, b] = hex(c.color || '#FF2D95');
    u8(c.tipo); u8(c.anim); u32(Math.round(c.dur)); u8(c.vel); u8(c.bri); u8(c.pal); u8(c.mus ? 1 : 0); u8(r); u8(g); u8(b);
    u8(c.trans); u16(Math.min(20000, Math.round(c.transMs))); u8(0);
  }
  for (const t of textos) {
    const [r, g, b] = hex(t.color || '#FFFFFF'); const txt = normalizarTexto(t.txt).slice(0, 41);
    u32(Math.round(t.ini)); u32(Math.round(t.dur)); u8(t.col); u8(r); u8(g); u8(b); u8(t.modo); u8(t.pos); u8(t.vel); u16(Math.round(t.fade)); u8(0);
    u8(txt.length); for (const ch of txt) u8(ch.charCodeAt(0));
  }
  return new Uint8Array(out);
};

const colorClip = (c) => {
  if (c.tipo === 4) return c.color;
  if (c.tipo === 5) return '#2A2A33';
  if (c.tipo === 1) return '#B45309';
  if (c.tipo === 2 || c.tipo === 3) return '#0E7490';
  return `hsl(${(c.anim * 47) % 360}, 65%, 42%)`;
};
const nombreClip = (c) => (c.tipo === 0 ? `${ANIMS[c.anim]?.[1] || '✨'} ${ANIMS[c.anim]?.[0] || ''}` : `${TIPOS[c.tipo][1]} ${TIPOS[c.tipo][2]}`);

// ---------- Piezas chicas ----------
function Chips({ C, lista, valor, onElegir, chico }) {
  return (
    <View style={e.chips}>
      {lista.map(([v, ic, n]) => (
        <TouchableOpacity key={v} onPress={() => { tocar(); onElegir(v); }}
          style={[e.chip, chico && { paddingHorizontal: 9, paddingVertical: 7 }, { borderColor: valor === v ? C.acento : C.borde, backgroundColor: valor === v ? '#2A0F22' : C.sup2 }]}>
          <Text style={{ color: valor === v ? C.texto : C.suave, fontWeight: '700', fontSize: 13 }}>{n !== undefined ? `${ic} ${n}` : ic}</Text>
        </TouchableOpacity>
      ))}
    </View>
  );
}

// Duración: − / + y escribir el número con su unidad
function CampoTiempo({ C, valor, min = 100, max = 36000000, onCambio, titulo }) {
  const [editando, setEditando] = useState(false);
  const [num, setNum] = useState('');
  const [unidad, setUnidad] = useState(1000);
  const paso = valor < 2000 ? 100 : valor < 10000 ? 500 : valor < 60000 ? 1000 : valor < 600000 ? 10000 : valor < 3600000 ? 60000 : 600000;
  const poner = (v) => onCambio(Math.max(min, Math.min(max, Math.round(v))));
  const confirmar = () => {
    const n = parseFloat(num.replace(',', '.'));
    if (n >= 0) poner(n * unidad);
    setEditando(false); setNum('');
  };
  return (
    <View style={{ marginTop: 10 }}>
      <Text style={[e.etq, { color: C.suave }]}>{titulo}</Text>
      <View style={e.filaT}>
        <TouchableOpacity style={[e.masMenos, { borderColor: C.borde }]} onPress={() => { tocar(); poner(valor - paso); }}><Text style={e.masMenosTxt}>−</Text></TouchableOpacity>
        <TouchableOpacity style={[e.valorT, { borderColor: C.borde }]} onPress={() => { setEditando(true); setUnidad(valor >= 3600000 ? 3600000 : valor >= 60000 ? 60000 : 1000); }}>
          <Text style={{ color: C.texto, fontSize: 20, fontWeight: '900' }}>{fmt(valor)}</Text>
          <Text style={{ color: C.suave, fontSize: 11 }}>tocá para escribir</Text>
        </TouchableOpacity>
        <TouchableOpacity style={[e.masMenos, { borderColor: C.borde }]} onPress={() => { tocar(); poner(valor + paso); }}><Text style={e.masMenosTxt}>+</Text></TouchableOpacity>
      </View>
      {editando && (
        <View style={[e.filaT, { marginTop: 8 }]}>
          <TextInput autoFocus value={num} onChangeText={(t) => setNum(t.replace(/[^0-9.,]/g, ''))} keyboardType="decimal-pad" placeholder="Ej: 2,5"
            placeholderTextColor={C.suave} style={[e.entrada, { color: C.texto, borderColor: C.acento }]} onSubmitEditing={confirmar} returnKeyType="done" maxLength={7} />
          {[[1000, 's'], [60000, 'min'], [3600000, 'h']].map(([u, t]) => (
            <TouchableOpacity key={u} onPress={() => setUnidad(u)} style={[e.chip, { borderColor: unidad === u ? C.acento2 : C.borde, backgroundColor: C.sup2 }]}>
              <Text style={{ color: unidad === u ? C.texto : C.suave, fontWeight: '800' }}>{t}</Text>
            </TouchableOpacity>
          ))}
          <TouchableOpacity onPress={confirmar} style={[e.chip, { backgroundColor: C.acento, borderColor: C.acento }]}><Text style={{ color: '#fff', fontWeight: '900' }}>OK</Text></TouchableOpacity>
        </View>
      )}
    </View>
  );
}

function Muestras({ C, valor, onElegir }) {
  return (
    <View style={[e.chips, { marginTop: 8 }]}>
      {MUESTRAS.map((m) => (
        <TouchableOpacity key={m} onPress={() => { tocar(); onElegir(m); }}
          style={{ width: 34, height: 34, borderRadius: 17, backgroundColor: m, borderWidth: 3, borderColor: valor?.toUpperCase() === m ? C.texto : 'transparent' }} />
      ))}
    </View>
  );
}

// ---------- Arrastrables de la línea de tiempo ----------
// Crea un PanResponder que siempre llama a la última versión de los callbacks
function useArrastre(cbs) {
  const ref = useRef(cbs); ref.current = cbs;
  return useRef(PanResponder.create({
    onStartShouldSetPanResponder: () => true,
    onMoveShouldSetPanResponder: () => true,
    onPanResponderTerminationRequest: () => false,
    onPanResponderGrant: (ev, g) => ref.current.inicio && ref.current.inicio(ev, g),
    onPanResponderMove: (ev, g) => ref.current.mover && ref.current.mover(g.dx, g, ev),
    onPanResponderRelease: (ev, g) => ref.current.fin && ref.current.fin(g.dx, g),
    onPanResponderTerminate: (ev, g) => ref.current.fin && ref.current.fin(g.dx, g),
  })).current;
}

function BloqueClip({ C, c, i, x, w, sel, pps, onSel, onDur, onTrans, onMover, onArrastre, mostrarTr, onDesplazar }) {
  const base = useRef({}); const [dxVis, setDxVis] = useState(0);
  const movio = useRef(false);
  const cuerpo = useArrastre({
    inicio: () => { base.current = { acum: 0 }; movio.current = false; if (!sel) onDesplazar(null); },
    mover: (dx) => {
      if (Math.abs(dx) > 6) movio.current = true;
      if (!sel) { if (movio.current) onDesplazar(dx); return; }
      if (!movio.current) return;
      onArrastre(true);
      const r = onMover(i, dx - base.current.acum);   // devuelve cuántos px se "consumieron" al cambiar de lugar
      if (r) base.current.acum += r;
      setDxVis(dx - base.current.acum);
    },
    fin: () => { if (!movio.current) onSel(); setDxVis(0); onArrastre(false); },
  });
  const borde = useArrastre({
    inicio: () => { base.current = { dur: c.dur }; onSel(true); onArrastre(true); tocar(5); },
    mover: (dx) => onDur(i, Math.max(100, snap(base.current.dur + (dx / pps) * 1000, pps))),
    fin: () => onArrastre(false, true),
  });
  const tr = useArrastre({
    inicio: () => { base.current = { t: c.transMs }; onArrastre(true); tocar(5); },
    mover: (dx) => onTrans(i, Math.max(0, Math.min(20000, c.dur, Math.round((base.current.t + (dx / pps) * 1000) / 50) * 50))),
    fin: () => onArrastre(false, true),
  });
  const trW = c.trans && c.transMs ? Math.max(4, (c.transMs / 1000) * pps) : 0;
  return (
    <View style={{ position: 'absolute', left: x + dxVis, width: Math.max(6, w), top: 0, bottom: 0, zIndex: sel ? 5 : 1, opacity: dxVis ? .85 : 1 }}>
      <View {...cuerpo.panHandlers} style={[e.bloque, { backgroundColor: colorClip(c), borderColor: sel ? '#fff' : 'rgba(0,0,0,.35)', borderWidth: sel ? 2 : 1 }]}>
        {mostrarTr && trW > 0 && <View pointerEvents="none" style={[e.rayado, { width: Math.min(trW, w) }]}>
          {Array.from({ length: Math.min(30, Math.ceil(Math.min(trW, w) / 7)) }).map((_, k) => <View key={k} style={[e.raya, { left: k * 7 }]} />)}
        </View>}
        {w > 26 && <Text numberOfLines={1} style={e.bloqueTxt}>{nombreClip(c)}</Text>}
        {w > 46 && <Text numberOfLines={1} style={e.bloqueSub}>{fmt(c.dur)}{c.mus ? ' · 🎤' : ''}</Text>}
      </View>
      {sel && <View {...borde.panHandlers} style={e.asaDer}><View style={e.asaRaya} /></View>}
      {sel && mostrarTr && c.trans > 0 && (
        <View {...tr.panHandlers} style={[e.asaTr, { left: Math.min(trW, w) - 14 }]}><Text style={{ fontSize: 11 }}>{TRANSICIONES[c.trans][1]}</Text></View>
      )}
    </View>
  );
}

function BloqueTexto({ C, t, i, x, w, sel, pps, onSel, onCambio, onArrastre, onDesplazar }) {
  const base = useRef({}); const movio = useRef(false);
  const cuerpo = useArrastre({
    inicio: () => { base.current = { ini: t.ini }; movio.current = false; if (!sel) onDesplazar(null); },
    mover: (dx) => {
      if (Math.abs(dx) > 6) movio.current = true;
      if (!movio.current) return;
      if (!sel) { onDesplazar(dx); return; }
      onArrastre(true); onCambio(i, { ini: Math.max(0, snap(base.current.ini + (dx / pps) * 1000, pps)) });
    },
    fin: () => { if (!movio.current) onSel(); onArrastre(false, movio.current && sel); },
  });
  const izq = useArrastre({
    inicio: () => { base.current = { ini: t.ini, fin: t.ini + t.dur }; onArrastre(true); tocar(5); },
    mover: (dx) => { const ini = Math.max(0, Math.min(base.current.fin - 200, snap(base.current.ini + (dx / pps) * 1000, pps))); onCambio(i, { ini, dur: base.current.fin - ini }); },
    fin: () => onArrastre(false, true),
  });
  const der = useArrastre({
    inicio: () => { base.current = { dur: t.dur }; onArrastre(true); tocar(5); },
    mover: (dx) => onCambio(i, { dur: Math.max(200, snap(base.current.dur + (dx / pps) * 1000, pps)) }),
    fin: () => onArrastre(false, true),
  });
  const fondo = t.col === 3 ? t.color : t.col === 1 ? '#A16207' : t.col === 2 ? '#C2410C' : '#7C3AED';
  return (
    <View style={{ position: 'absolute', left: x, width: Math.max(8, w), top: 0, bottom: 0, zIndex: sel ? 5 : 1 }}>
      <View {...cuerpo.panHandlers} style={[e.bloque, { backgroundColor: fondo, borderColor: sel ? '#fff' : 'rgba(0,0,0,.35)', borderWidth: sel ? 2 : 1, paddingVertical: 2 }]}>
        {w > 20 && <Text numberOfLines={1} style={[e.bloqueTxt, t.col === 3 && ['#FFFFFF', '#FDE047', '#4ADE80', '#00FFAA', '#22D3EE'].includes(t.color) && { color: '#111' }]}>💬 {normalizarTexto(t.txt).replace(/\^/g, 'Ñ').replace(/\*/g, '❤') || '(vacío)'}</Text>}
      </View>
      {sel && <View {...izq.panHandlers} style={e.asaIzq}><View style={e.asaRaya} /></View>}
      {sel && <View {...der.panHandlers} style={e.asaDer}><View style={e.asaRaya} /></View>}
    </View>
  );
}

// ---------- Cursor y reloj: se actualizan solos (el resto del editor no se redibuja 12 veces por segundo) ----------
function usePos(store) {
  const [p, setP] = useState(store.pos);
  useEffect(() => { const f = (v) => setP(v); store.subs.add(f); return () => store.subs.delete(f); }, [store]);
  return p;
}
const RelojGrande = React.memo(function RelojGrande({ store, color }) {
  const p = usePos(store);
  return <Text style={{ color, fontSize: 28, fontWeight: '900', fontVariant: ['tabular-nums'] }}>{reloj(p)}</Text>;
});
const Cursor = React.memo(function Cursor({ store, gutter, pps, off, ancho, color }) {
  const p = usePos(store);
  const x = gutter + (p / 1000) * pps - off;
  if (x < gutter - 1 || x > ancho) return null;
  return (
    <View pointerEvents="none" style={[e.cursor, { left: x - 1 }]}>
      <View style={[e.cursorCabeza, { backgroundColor: color }]} />
      <View style={{ flex: 1, width: 2, backgroundColor: color }} />
    </View>
  );
});

// ---------- Editor ----------
export default function Editor({ C, visible, onCerrar, proyectos, proyectoId, onGuardar, conectado, teleRef, prendida }) {
  const anchoPant = Dimensions.get('window').width;
  const GUTTER = 34;
  const [p, setP] = useState(() => proyectos.find((x) => x.id === proyectoId) || proyectos[0] || proyectoNuevo());
  const [sel, setSel] = useState(null);       // { tipo: 'c' | 't', i }
  const store = useRef({ pos: 0, subs: new Set() }).current;   // ms del cursor (fuera del estado de React)
  const [play, setPlay] = useState(true);
  const [pps, setPps] = useState(20);         // pixeles por segundo (zoom)
  const [off, setOff] = useState(0);          // scroll de la línea de tiempo (px)
  const [anchoTL, setAnchoTL] = useState(anchoPant - 24);
  const [verProyectos, setVerProyectos] = useState(false);
  const [renombrar, setRenombrar] = useState(null);
  const [arrastrando, setArrastrando] = useState(false);
  const historial = useRef([]);
  const total = duracionTotal(p);
  const reloj0 = useRef({ pos: 0, t: Date.now() });
  const pRef = useRef(p); pRef.current = p;
  const est = useRef({ pos: 0 }); est.current = { pos: store.pos, play, pps, off, total, anchoTL };
  const setPos = (t) => {
    store.pos = t; est.current.pos = t; store.subs.forEach((f) => f(t));
    const s = est.current;
    if (s.play && !arrastrandoRef.current) { const x = (t / 1000) * s.pps - s.off; if (x > s.anchoTL - 34 - 30 || x < 0) setOff(clampOff((t / 1000) * s.pps - 40)); }
  };
  const pos = store.pos;

  // Al abrir: cargar el proyecto elegido y ajustar el zoom para que entre entero
  useEffect(() => {
    if (!visible) return;
    const q = proyectos.find((x) => x.id === proyectoId) || proyectos[0] || proyectoNuevo();
    setP(q); setSel(null); setPos(0); setPlay(true); setOff(0); historial.current = [];
    reloj0.current = { pos: 0, t: Date.now() };
    setPps(Math.max(.05, Math.min(200, (anchoTL - GUTTER - 20) / (duracionTotal(q) / 1000))));
    if (!proyectos.some((x) => x.id === q.id) || proyectoId !== q.id) onGuardar(q, q.id);   // que quede guardado desde el principio
    enviarProyecto(serializar(q), 0, false).then(() => enviarConfig({ esc: ESC_PROYECTO, on: 1 }));
  }, [visible]); // eslint-disable-line

  // Al reconectar: volver a mandar el proyecto
  useEffect(() => {
    if (visible && conectado) enviarProyecto(serializar(pRef.current), est.current.pos, !est.current.play).then(() => enviarConfig({ esc: ESC_PROYECTO }));
  }, [conectado]); // eslint-disable-line

  // Guardar en el celular y mandar a la matriz (agrupado)
  const tGuardar = useRef(null), tEnviar = useRef(null);
  const sincronizar = useCallback((q, inmediato) => {
    clearTimeout(tEnviar.current);
    const mandar = () => { const s = est.current; enviarProyecto(serializar(q), s.pos, !s.play); };
    if (inmediato) mandar(); else tEnviar.current = setTimeout(mandar, 250);
    clearTimeout(tGuardar.current);
    tGuardar.current = setTimeout(() => onGuardar(q), 600);
  }, [onGuardar]);
  useEffect(() => () => { clearTimeout(tGuardar.current); clearTimeout(tEnviar.current); }, []);

  const cambiarP = (fn, { hist = true, enviar = true } = {}) => {
    setP((viejo) => {
      const nuevo = typeof fn === 'function' ? fn(viejo) : fn;
      if (hist) { historial.current.push(viejo); if (historial.current.length > 40) historial.current.shift(); }
      if (enviar) sincronizar(nuevo);
      return nuevo;
    });
  };
  const deshacer = () => {
    const v = historial.current.pop(); if (!v) return;
    tocar(); setSel(null); setP(v); sincronizar(v, true);
  };

  // Reloj del cursor: corre solo mientras se reproduce y se corrige con lo que informa la matriz
  useEffect(() => {
    if (!visible) return;
    const iv = setInterval(() => {
      if (!est.current.play || arrastrandoRef.current) return;
      const tot = est.current.total; let t = reloj0.current.pos + (Date.now() - reloj0.current.t);
      if (t >= tot) { if (pRef.current.loop) t %= tot; else { t = tot - 1; } }
      // corregir con lo que informa la matriz (si se desfasó más de medio segundo)
      const tl = teleRef && teleRef.current;
      if (tl && tl.es === ESC_PROYECTO && typeof tl.pjt === 'number' && tl !== ultTele.current) {
        ultTele.current = tl;
        let d = Math.abs(tl.pjt + 150 - t); d = Math.min(d, tot - d);
        if (d > 500) { reloj0.current = { pos: tl.pjt + 150, t: Date.now() }; t = (tl.pjt + 150) % tot; }
      }
      setPos(t);
    }, 66);
    return () => clearInterval(iv);
  }, [visible]); // eslint-disable-line
  const ultTele = useRef(null);
  const irA = (ms, { mandar = true, pausar } = {}) => {
    const t = Math.max(0, Math.min(est.current.total - 1, ms));
    reloj0.current = { pos: t, t: Date.now() }; setPos(t);
    const pz = pausar === undefined ? !est.current.play : pausar;
    if (mandar) enviarConfig(pz ? { pjz: 1, pjp: Math.round(t) } : { pjp: Math.round(t), pjz: 0 });
  };
  const alternarPlay = () => {
    tocar(12);
    const nuevo = !play; setPlay(nuevo);
    reloj0.current = { pos: store.pos, t: Date.now() };
    enviarConfig(nuevo ? { pjp: Math.round(store.pos), pjz: 0, esc: ESC_PROYECTO } : { pjz: 1, pjp: Math.round(store.pos) });
  };

  // Arrastres: mientras se arrastra no se mueve el cursor; al soltar se manda enseguida
  const arrastrandoRef = useRef(false);
  const onArrastre = (si, soltoConCambio) => {
    arrastrandoRef.current = si; setArrastrando(si); pausarPantalla(si);
    if (!si && soltoConCambio) sincronizar(pRef.current, true);
  };
  const empezoArrastre = useRef(false);
  const conHistorial = () => { if (!empezoArrastre.current) { historial.current.push(pRef.current); empezoArrastre.current = true; } };
  useEffect(() => { if (!arrastrando) empezoArrastre.current = false; }, [arrastrando]);

  // ---------- Operaciones ----------
  const inicioClip = (i) => p.clips.slice(0, i).reduce((a, c) => a + c.dur, 0);
  const cambiarClip = (i, cambios, opts) => cambiarP((q) => ({ ...q, clips: q.clips.map((c, j) => (j === i ? { ...c, ...cambios } : c)) }), opts);
  const cambiarTexto = (i, cambios, opts) => cambiarP((q) => ({ ...q, textos: q.textos.map((t, j) => (j === i ? { ...t, ...cambios } : t)) }), opts);
  const agregarClip = () => {
    if (p.clips.length >= MAX_CLIPS) return Alert.alert('Editor', `Hasta ${MAX_CLIPS} bloques por proyecto.`);
    tocar(15);
    const donde = sel?.tipo === 'c' ? sel.i + 1 : p.clips.length;
    const usados = new Set(p.clips.map((c) => c.anim));
    let an = Math.floor(Math.random() * PRIMERA_MUSICAL); for (let k = 0; k < 40 && usados.has(an); k++) an = (an + 7) % PRIMERA_MUSICAL;
    cambiarP((q) => { const cl = [...q.clips]; cl.splice(donde, 0, clipNuevo(an)); return { ...q, clips: cl }; });
    setSel({ tipo: 'c', i: donde });
  };
  const agregarTexto = () => {
    if (p.textos.length >= MAX_TEXTOS) return Alert.alert('Editor', `Hasta ${MAX_TEXTOS} textos por proyecto.`);
    tocar(15);
    const n = p.textos.length;
    cambiarP((q) => ({ ...q, textos: [...q.textos, textoNuevo(Math.min(Math.round(store.pos / 100) * 100, Math.max(0, total - 1000)))] }));
    setSel({ tipo: 't', i: n });
  };
  const borrar = () => {
    if (!sel) return; tocar(20);
    if (sel.tipo === 'c') { if (p.clips.length <= 1) return Alert.alert('Editor', 'Tiene que quedar al menos un bloque de fondo.'); cambiarP((q) => ({ ...q, clips: q.clips.filter((_, j) => j !== sel.i) })); }
    else cambiarP((q) => ({ ...q, textos: q.textos.filter((_, j) => j !== sel.i) }));
    setSel(null);
  };
  const duplicar = () => {
    if (!sel) return; tocar(15);
    if (sel.tipo === 'c') {
      if (p.clips.length >= MAX_CLIPS) return;
      cambiarP((q) => { const cl = [...q.clips]; cl.splice(sel.i + 1, 0, { ...q.clips[sel.i], id: uid() }); return { ...q, clips: cl }; });
      setSel({ tipo: 'c', i: sel.i + 1 });
    } else {
      if (p.textos.length >= MAX_TEXTOS) return;
      const t = p.textos[sel.i];
      cambiarP((q) => ({ ...q, textos: [...q.textos, { ...t, id: uid(), ini: t.ini + t.dur }] }));
      setSel({ tipo: 't', i: p.textos.length });
    }
  };
  const moverClip = (i, d, hist = true) => {
    const j = i + d; if (j < 0 || j >= pRef.current.clips.length) return 0;
    tocar(10);
    cambiarP((q) => { const cl = [...q.clips]; [cl[i], cl[j]] = [cl[j], cl[i]]; return { ...q, clips: cl }; }, { hist, enviar: hist });
    setSel({ tipo: 'c', i: j });
    return 1;
  };
  // Arrastrar un bloque seleccionado: cuando pasa la mitad del vecino, cambian de lugar
  const ultCambio = useRef(0);
  const arrastrarClip = (i, dx) => {
    conHistorial();
    if (Date.now() - ultCambio.current < 150) return 0;   // esperar a que se redibuje
    const q = pRef.current;
    if (dx > 0 && i + 1 < q.clips.length) { const wv = (q.clips[i + 1].dur / 1000) * est.current.pps; if (dx > wv / 2) { ultCambio.current = Date.now(); moverClip(i, 1, false); return wv; } }
    if (dx < 0 && i > 0) { const wv = (q.clips[i - 1].dur / 1000) * est.current.pps; if (-dx > wv / 2) { ultCambio.current = Date.now(); moverClip(i, -1, false); return -wv; } }
    return 0;
  };

  // ---------- Línea de tiempo: desplazar, zoom con dos dedos, tocar la regla para ir ----------
  const xDe = (ms) => GUTTER + (ms / 1000) * pps - off;
  const maxOff = Math.max(0, (total / 1000) * pps + 80 - (anchoTL - GUTTER));
  const clampOff = (o, z = est.current.pps) => Math.max(0, Math.min(Math.max(0, (est.current.total / 1000) * z + 80 - (est.current.anchoTL - GUTTER)), o));
  const pinch = useRef(null);
  const fondoPan = useArrastre({
    inicio: (ev) => { pausarPantalla(true); pinch.current = { off: est.current.off, d: null, pps: est.current.pps, movio: false, x: ev.nativeEvent.locationX }; },
    mover: (dx, g, ev) => {
      const tq = ev.nativeEvent.touches;
      if (tq && tq.length >= 2) {
        const d = Math.hypot(tq[0].pageX - tq[1].pageX, tq[0].pageY - tq[1].pageY);
        if (!pinch.current.d) { pinch.current.d = d; pinch.current.pps = est.current.pps; pinch.current.cx = (tq[0].locationX + tq[1].locationX) / 2; pinch.current.off = est.current.off; return; }
        const z = Math.max(.02, Math.min(300, pinch.current.pps * (d / pinch.current.d)));
        const msCentro = ((pinch.current.cx - GUTTER + pinch.current.off) / pinch.current.pps) * 1000;
        setPps(z); setOff(clampOff((msCentro / 1000) * z - (pinch.current.cx - GUTTER), z)); pinch.current.movio = true;
        return;
      }
      if (pinch.current.d) return;
      if (Math.abs(dx) > 4) pinch.current.movio = true;
      setOff(clampOff(pinch.current.off - dx));
    },
    fin: () => { pausarPantalla(false); if (!pinch.current.movio) setSel(null); },
  });
  const regla = useArrastre({
    inicio: (ev) => { arrastrandoRef.current = true; const ms = ((ev.nativeEvent.locationX - GUTTER + est.current.off) / est.current.pps) * 1000; pinch.current = { x0: ev.nativeEvent.locationX, ult: 0 }; irA(ms, { pausar: !est.current.play }); },
    mover: (dx) => {
      const ms = ((pinch.current.x0 + dx - GUTTER + est.current.off) / est.current.pps) * 1000;
      const t = Math.max(0, Math.min(est.current.total - 1, ms)); setPos(t); reloj0.current = { pos: t, t: Date.now() };
      if (Date.now() - pinch.current.ult > 120) { pinch.current.ult = Date.now(); enviarConfig(est.current.play ? { pjp: Math.round(t), pjz: 0 } : { pjz: 1, pjp: Math.round(t) }); }
    },
    fin: () => { arrastrandoRef.current = false; irA(est.current.pos); },
  });
  const desp0 = useRef(0);
  const desplazar = (dx) => { if (dx === null) { desp0.current = est.current.off; return; } setOff(clampOff(desp0.current - dx)); };
  const zoom = (k) => {
    tocar();
    const z = Math.max(.02, Math.min(300, pps * k));
    const msCursor = store.pos; const xc = xDe(msCursor) - GUTTER;
    setPps(z); setOff(clampOff((msCursor / 1000) * z - Math.max(0, Math.min(anchoTL - GUTTER - 20, xc)), z));
  };
  const ajustar = () => { tocar(); const z = Math.max(.02, Math.min(300, (anchoTL - GUTTER - 20) / (total / 1000))); setPps(z); setOff(0); };


  // Marcas de la regla
  const marcas = useMemo(() => {
    const pasos = [.1, .25, .5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200];
    const paso = pasos.find((s) => s * pps >= 56) || 7200;
    const desde = Math.max(0, Math.floor((off / pps) / paso) * paso), hasta = (off + anchoTL) / pps;
    const l = []; for (let s = desde; s <= hasta && l.length < 80; s += paso) l.push(s);
    return { l, paso };
  }, [pps, off, anchoTL]);

  // ---------- Inspector ----------
  const c = sel?.tipo === 'c' ? p.clips[sel.i] : null;
  const t = sel?.tipo === 't' ? p.textos[sel.i] : null;

  const inspectorClip = c && (
    <View>
      <View style={e.filaTitulo}>
        <Text style={[e.titInsp, { color: C.texto }]} numberOfLines={1}>{nombreClip(c)}</Text>
        <Text style={{ color: C.suave, fontWeight: '700' }}>bloque {sel.i + 1}/{p.clips.length} · empieza {fmt(inicioClip(sel.i))}</Text>
      </View>
      <Chips C={C} lista={TIPOS} valor={c.tipo} onElegir={(v) => cambiarClip(sel.i, { tipo: v })} chico />
      {c.tipo === 0 && (
        <ScrollView key={`an${sel.i}`} horizontal showsHorizontalScrollIndicator={false} style={{ marginTop: 10 }} contentContainerStyle={{ gap: 7 }} contentOffset={{ x: Math.max(0, c.anim * 85 - 120), y: 0 }}>
          {ANIMS.map(([n, ic], k) => (
            <TouchableOpacity key={k} onPress={() => { tocar(); cambiarClip(sel.i, { anim: k }); }}
              style={[e.animBtn, { borderColor: c.anim === k ? C.acento : C.borde, backgroundColor: c.anim === k ? '#2A0F22' : C.sup2 }]}>
              <Text style={{ fontSize: 22 }}>{ic}</Text>
              <Text numberOfLines={2} style={{ color: c.anim === k ? C.texto : C.suave, fontSize: 11, fontWeight: '700', textAlign: 'center' }}>{n}</Text>
            </TouchableOpacity>
          ))}
        </ScrollView>
      )}
      {c.tipo === 1 && <Text style={[e.ayuda, { color: C.suave }]}>Muestra el dibujo que tenés en la pestaña 🎨 Dibujo.</Text>}
      {c.tipo === 3 && <Text style={[e.ayuda, { color: C.suave }]}>Usa la cuenta regresiva que configuraste en ⏰ Reloj.</Text>}
      {c.tipo === 4 && <Muestras C={C} valor={c.color} onElegir={(m) => cambiarClip(sel.i, { color: m })} />}
      <CampoTiempo C={C} titulo="DURACIÓN" valor={c.dur} min={100} max={36000000} onCambio={(v) => cambiarClip(sel.i, { dur: v, transMs: Math.min(c.transMs, v) })} />

      <Text style={[e.etq, { color: C.suave, marginTop: 14 }]}>TRANSICIÓN DE ENTRADA</Text>
      <Chips C={C} lista={TRANSICIONES} valor={c.trans} onElegir={(v) => cambiarClip(sel.i, { trans: v, transMs: v && !c.transMs ? Math.min(600, c.dur) : c.transMs })} chico />
      {c.trans > 0 && (<>
        <View style={e.filaTitulo}><Text style={[e.etq, { color: C.suave }]}>DURACIÓN DE LA TRANSICIÓN</Text><Text style={{ color: C.texto, fontWeight: '900' }}>{fmt(c.transMs)}</Text></View>
        <Deslizador valor={Math.min(c.transMs, 5000)} min={0} max={5000} colorRelleno={C.acento2}
          onCambio={(v) => cambiarClip(sel.i, { transMs: Math.min(c.dur, Math.round(v / 50) * 50) }, { hist: false })} />
        <View style={e.chips}>
          {[100, 300, 600, 1000, 2000, 5000, 10000].map((v) => (
            <TouchableOpacity key={v} onPress={() => { tocar(); cambiarClip(sel.i, { transMs: Math.min(c.dur, v) }); }}
              style={[e.chip, { paddingVertical: 6, borderColor: c.transMs === v ? C.acento2 : C.borde, backgroundColor: C.sup2 }]}>
              <Text style={{ color: c.transMs === v ? C.texto : C.suave, fontWeight: '700', fontSize: 12 }}>{fmt(v)}</Text>
            </TouchableOpacity>
          ))}
        </View>
        {sel.i === 0 && <Text style={[e.ayuda, { color: C.suave }]}>En el primer bloque se ve cuando el proyecto vuelve a empezar (en loop).</Text>}
      </>)}

      {c.tipo !== 5 && c.tipo !== 4 && c.tipo !== 1 && (<>
        <View style={e.filaTitulo}><Text style={[e.etq, { color: C.suave }]}>VELOCIDAD</Text><Text style={{ color: C.texto, fontWeight: '900' }}>{(c.vel / 10).toFixed(1).replace('.', ',')}×</Text></View>
        <Deslizador valor={c.vel} min={1} max={50} onCambio={(v) => cambiarClip(sel.i, { vel: v }, { hist: false })} />
      </>)}
      <View style={e.filaTitulo}><Text style={[e.etq, { color: C.suave }]}>BRILLO DEL BLOQUE</Text><Text style={{ color: C.texto, fontWeight: '900' }}>{c.bri}%</Text></View>
      <Deslizador valor={c.bri} min={0} max={100} colorRelleno={C.amarillo} onCambio={(v) => cambiarClip(sel.i, { bri: v }, { hist: false })} />
      {(c.tipo === 0 || c.tipo === 2 || c.tipo === 3) && (<>
        <Text style={[e.etq, { color: C.suave, marginTop: 10 }]}>COLORES</Text>
        <Chips C={C} lista={PALETAS.map(([v, n]) => [v, n])} valor={c.pal} onElegir={(v) => cambiarClip(sel.i, { pal: v })} chico />
      </>)}
      <TouchableOpacity onPress={() => { tocar(); cambiarClip(sel.i, { mus: c.mus ? 0 : 1 }); }} style={[e.fila2, { borderColor: c.mus ? C.verde : C.borde }]}>
        <Text style={{ color: C.texto, fontWeight: '800', flex: 1 }}>🎤 Late con la música</Text>
        <Text style={{ color: c.mus ? C.verde : C.suave, fontWeight: '900' }}>{c.mus ? 'SÍ' : 'NO'}</Text>
      </TouchableOpacity>
      <View style={[e.chips, { marginTop: 14 }]}>
        <TouchableOpacity style={[e.accion, { borderColor: C.borde }]} onPress={() => moverClip(sel.i, -1)}><Text style={e.accionTxt}>◀ Antes</Text></TouchableOpacity>
        <TouchableOpacity style={[e.accion, { borderColor: C.borde }]} onPress={() => moverClip(sel.i, 1)}><Text style={e.accionTxt}>Después ▶</Text></TouchableOpacity>
        <TouchableOpacity style={[e.accion, { borderColor: C.borde }]} onPress={() => irA(inicioClip(sel.i))}><Text style={e.accionTxt}>⏮ Ir al bloque</Text></TouchableOpacity>
        <TouchableOpacity style={[e.accion, { borderColor: C.borde }]} onPress={duplicar}><Text style={e.accionTxt}>⧉ Duplicar</Text></TouchableOpacity>
        <TouchableOpacity style={[e.accion, { borderColor: C.rojo }]} onPress={borrar}><Text style={[e.accionTxt, { color: C.rojo }]}>🗑 Borrar</Text></TouchableOpacity>
      </View>
    </View>
  );

  const inspectorTexto = t && (
    <View>
      <View style={e.filaTitulo}>
        <Text style={[e.titInsp, { color: C.texto }]}>💬 Texto encima</Text>
        <Text style={{ color: C.suave, fontWeight: '700' }}>{fmt(t.ini)} → {fmt(t.ini + t.dur)}</Text>
      </View>
      <TextInput value={t.txt} onChangeText={(v) => cambiarTexto(sel.i, { txt: v }, { hist: false })} placeholder="Escribí el mensaje" placeholderTextColor={C.suave}
        maxLength={41} autoCapitalize="characters" style={[e.entradaTxt, { color: C.texto, borderColor: C.borde }]} />
      {!!t.txt && normalizarTexto(t.txt) !== t.txt.toUpperCase() && <Text style={[e.ayuda, { color: C.suave }]}>Se va a ver: {normalizarTexto(t.txt).replace(/\^/g, 'Ñ').replace(/\*/g, '❤')}</Text>}
      <CampoTiempo C={C} titulo="EMPIEZA EN" valor={t.ini} min={0} max={36000000} onCambio={(v) => cambiarTexto(sel.i, { ini: v })} />
      <CampoTiempo C={C} titulo="DURA" valor={t.dur} min={200} max={36000000} onCambio={(v) => cambiarTexto(sel.i, { dur: v })} />
      <Text style={[e.etq, { color: C.suave, marginTop: 12 }]}>CÓMO SE MUEVE</Text>
      <Chips C={C} lista={MODOS.map(([v, n]) => [v, n])} valor={t.modo} onElegir={(v) => cambiarTexto(sel.i, { modo: v })} chico />
      {t.modo === 3 && <Text style={[e.ayuda, { color: C.suave }]}>Quieto entra si es corto (hasta 2 letras por renglón, 2 renglones). Si no entra, pasa.</Text>}
      {t.modo !== 2 && (<>
        <Text style={[e.etq, { color: C.suave, marginTop: 10 }]}>DÓNDE</Text>
        <Chips C={C} lista={POSICIONES.map(([v, n]) => [v, n])} valor={t.pos} onElegir={(v) => cambiarTexto(sel.i, { pos: v })} chico />
      </>)}
      <Text style={[e.etq, { color: C.suave, marginTop: 10 }]}>COLOR</Text>
      <Chips C={C} lista={COLORES_TXT} valor={t.col} onElegir={(v) => cambiarTexto(sel.i, { col: v })} chico />
      {t.col === 3 && <Muestras C={C} valor={t.color} onElegir={(m) => cambiarTexto(sel.i, { color: m })} />}
      {t.modo !== 3 && (<>
        <View style={e.filaTitulo}><Text style={[e.etq, { color: C.suave }]}>VELOCIDAD</Text><Text style={{ color: C.texto, fontWeight: '900' }}>{(t.vel / 10).toFixed(1).replace('.', ',')}×</Text></View>
        <Deslizador valor={t.vel} min={1} max={50} onCambio={(v) => cambiarTexto(sel.i, { vel: v }, { hist: false })} />
      </>)}
      <View style={e.filaTitulo}><Text style={[e.etq, { color: C.suave }]}>APARECE Y DESAPARECE EN</Text><Text style={{ color: C.texto, fontWeight: '900' }}>{t.fade ? fmt(t.fade) : 'de golpe'}</Text></View>
      <Deslizador valor={t.fade} min={0} max={3000} colorRelleno={C.acento2} onCambio={(v) => cambiarTexto(sel.i, { fade: Math.round(v / 50) * 50 }, { hist: false })} />
      <View style={[e.chips, { marginTop: 14 }]}>
        <TouchableOpacity style={[e.accion, { borderColor: C.borde }]} onPress={() => { tocar(); cambiarTexto(sel.i, { ini: Math.round(store.pos) }); }}><Text style={e.accionTxt}>📍 Que empiece acá</Text></TouchableOpacity>
        <TouchableOpacity style={[e.accion, { borderColor: C.borde }]} onPress={() => irA(t.ini)}><Text style={e.accionTxt}>⏮ Ir al texto</Text></TouchableOpacity>
        <TouchableOpacity style={[e.accion, { borderColor: C.borde }]} onPress={duplicar}><Text style={e.accionTxt}>⧉ Duplicar</Text></TouchableOpacity>
        <TouchableOpacity style={[e.accion, { borderColor: C.rojo }]} onPress={borrar}><Text style={[e.accionTxt, { color: C.rojo }]}>🗑 Borrar</Text></TouchableOpacity>
      </View>
    </View>
  );

  // ---------- Proyectos ----------
  const abrirProyecto = (q, guardarActual = true) => {
    tocar(); if (guardarActual) onGuardar(pRef.current); onGuardar(q, q.id); setVerProyectos(false); pRef.current = q;
    setP(q); setSel(null); historial.current = []; setPlay(true);
    reloj0.current = { pos: 0, t: Date.now() }; setPos(0); setOff(0);
    setPps(Math.max(.05, Math.min(200, (anchoTL - GUTTER - 20) / (duracionTotal(q) / 1000))));
    enviarProyecto(serializar(q), 0, false).then(() => enviarConfig({ esc: ESC_PROYECTO, on: 1 }));
  };
  const nuevoProyecto = () => abrirProyecto({ ...proyectoNuevo(`Show ${proyectos.length + 1}`) });
  const duplicarProyecto = () => abrirProyecto({ ...pRef.current, id: uid(), nombre: `${pRef.current.nombre} (copia)` });
  const borrarProyecto = (q) => Alert.alert('Borrar proyecto', `¿Borrar "${q.nombre}"? No se puede deshacer.`, [
    { text: 'Cancelar', style: 'cancel' },
    { text: 'Borrar', style: 'destructive', onPress: () => {
      const resto = proyectos.filter((x) => x.id !== q.id);
      const sig = resto[0] || proyectoNuevo();
      if (q.id === pRef.current.id) { onGuardar(null, sig.id, q.id); abrirProyecto(sig, false); }
      else onGuardar(null, null, q.id);
    } },
  ]);

  const tituloAlto = 22, altoFondo = 58, altoTexto = 40;
  const altoTL = tituloAlto + altoFondo + altoTexto + 14;
  let acum = 0;

  return (
    <Modal visible={visible} animationType="slide" onRequestClose={onCerrar} statusBarTranslucent navigationBarTranslucent={false}>
      <View style={[e.raiz, { backgroundColor: C.fondo, paddingTop: (StatusBar.currentHeight || 24) + 6 }]}>
        {/* Encabezado */}
        <View style={e.encabezado}>
          <TouchableOpacity onPress={() => { onGuardar(pRef.current); onCerrar(); }} style={[e.icono, { borderColor: C.borde }]}><Text style={e.iconoTxt}>✕</Text></TouchableOpacity>
          {renombrar !== null ? (
            <TextInput autoFocus value={renombrar} onChangeText={setRenombrar} maxLength={30} onSubmitEditing={() => { cambiarP((q) => ({ ...q, nombre: renombrar.trim() || q.nombre })); setRenombrar(null); }}
              onBlur={() => { cambiarP((q) => ({ ...q, nombre: renombrar.trim() || q.nombre })); setRenombrar(null); }} style={[e.nombreIn, { color: C.texto, borderColor: C.acento }]} />
          ) : (
            <TouchableOpacity style={{ flex: 1 }} onPress={() => setRenombrar(p.nombre)}>
              <Text style={[e.nombre, { color: C.texto }]} numberOfLines={1}>🎬 {p.nombre} <Text style={{ color: C.suave, fontSize: 13 }}>✎</Text></Text>
              <Text style={{ color: C.suave, fontSize: 12 }}>{p.clips.length} bloques · {p.textos.length} textos · {fmt(total, false)}</Text>
            </TouchableOpacity>
          )}
          <TouchableOpacity onPress={deshacer} disabled={!historial.current.length} style={[e.icono, { borderColor: C.borde, opacity: historial.current.length ? 1 : .35 }]}><Text style={e.iconoTxt}>↶</Text></TouchableOpacity>
          <TouchableOpacity onPress={() => setVerProyectos(true)} style={[e.icono, { borderColor: C.borde }]}><Text style={e.iconoTxt}>📁</Text></TouchableOpacity>
        </View>

        {/* Vista previa + controles */}
        <View style={[e.monitor, { backgroundColor: C.sup, borderColor: C.borde }]}>
          <View style={e.marco}><Pantalla ancho={84} prendida={prendida} fps={10} vivo={conectado} /></View>
          <View style={{ flex: 1, marginLeft: 14 }}>
            <RelojGrande store={store} color={C.texto} />
            <Text style={{ color: C.suave, fontSize: 13, fontWeight: '700' }}>de {reloj(total)} {p.loop ? '· 🔁 en loop' : '· una vez'}</Text>
            <View style={[e.filaT, { marginTop: 10, gap: 8 }]}>
              <TouchableOpacity onPress={() => { tocar(); irA(0); }} style={[e.ctrl, { borderColor: C.borde }]}><Text style={e.ctrlTxt}>⏮</Text></TouchableOpacity>
              <TouchableOpacity onPress={alternarPlay} style={[e.ctrl, e.ctrlPlay, { backgroundColor: C.acento }]}><Text style={[e.ctrlTxt, { fontSize: 22 }]}>{play ? '⏸' : '▶'}</Text></TouchableOpacity>
              <TouchableOpacity onPress={() => { tocar(); cambiarP((q) => ({ ...q, loop: q.loop ? 0 : 1 })); }} style={[e.ctrl, { borderColor: p.loop ? C.acento2 : C.borde }]}><Text style={e.ctrlTxt}>🔁</Text></TouchableOpacity>
            </View>
            {!conectado && <Text style={{ color: C.amarillo, fontSize: 12, marginTop: 6, fontWeight: '700' }}>Sin conexión: lo ves simulado y se manda solo al conectar.</Text>}
          </View>
        </View>

        {/* Barra de herramientas */}
        <View style={e.herr}>
          <TouchableOpacity onPress={agregarClip} style={[e.btnAdd, { backgroundColor: C.sup2, borderColor: C.borde }]}><Text style={[e.btnAddTxt, { color: C.texto }]}>＋ Bloque</Text></TouchableOpacity>
          <TouchableOpacity onPress={agregarTexto} style={[e.btnAdd, { backgroundColor: C.sup2, borderColor: C.borde }]}><Text style={[e.btnAddTxt, { color: C.texto }]}>＋ Texto</Text></TouchableOpacity>
          <View style={{ flex: 1 }} />
          <TouchableOpacity onPress={() => zoom(1 / 1.6)} style={[e.icono, { borderColor: C.borde }]}><Text style={e.iconoTxt}>－</Text></TouchableOpacity>
          <TouchableOpacity onPress={ajustar} style={[e.icono, { borderColor: C.borde, width: 50 }]}><Text style={[e.iconoTxt, { fontSize: 12 }]}>TODO</Text></TouchableOpacity>
          <TouchableOpacity onPress={() => zoom(1.6)} style={[e.icono, { borderColor: C.borde }]}><Text style={e.iconoTxt}>＋</Text></TouchableOpacity>
        </View>

        {/* Línea de tiempo */}
        <View onLayout={(ev) => setAnchoTL(ev.nativeEvent.layout.width)} style={[e.tl, { height: altoTL, backgroundColor: '#0B0B13', borderColor: C.borde }]} {...fondoPan.panHandlers}>
          {/* regla */}
          <View {...regla.panHandlers} style={[e.regla, { height: tituloAlto, borderColor: C.borde }]}>
            {marcas.l.map((s) => (
              <View key={s} pointerEvents="none" style={{ position: 'absolute', left: xDe(s * 1000), top: 0, bottom: 0 }}>
                <View style={{ width: 1, height: 7, backgroundColor: '#55556A' }} />
                <Text style={e.marca}>{fmt(s * 1000, marcas.paso < 1)}</Text>
              </View>
            ))}
          </View>
          {/* pista fondo */}
          <View style={{ position: 'absolute', top: tituloAlto + 4, left: 0, right: 0, height: altoFondo }}>
            {p.clips.map((cl, i) => {
              const x = xDe(acum); const w = (cl.dur / 1000) * pps; acum += cl.dur;
              if (x > anchoTL + 40 || x + w < GUTTER - 40) return null;
              return (
                <BloqueClip key={cl.id} C={C} c={cl} i={i} x={x} w={w} pps={pps} sel={sel?.tipo === 'c' && sel.i === i} mostrarTr={i > 0 || p.loop}
                  onSel={(forzar) => { tocar(); setSel(forzar === true || !(sel?.tipo === 'c' && sel.i === i) ? { tipo: 'c', i } : null); }}
                  onDur={(j, v) => { conHistorial(); cambiarClip(j, { dur: v, transMs: Math.min(pRef.current.clips[j].transMs, v) }, { hist: false, enviar: false }); }}
                  onTrans={(j, v) => { conHistorial(); cambiarClip(j, { transMs: v }, { hist: false, enviar: false }); }}
                  onMover={arrastrarClip} onArrastre={onArrastre} onDesplazar={desplazar} />
              );
            })}
          </View>
          {/* pista texto */}
          <View style={{ position: 'absolute', top: tituloAlto + altoFondo + 10, left: 0, right: 0, height: altoTexto }}>
            {p.textos.map((tx, i) => {
              const x = xDe(tx.ini), w = (tx.dur / 1000) * pps;
              if (x > anchoTL + 40 || x + w < GUTTER - 40) return null;
              return (
                <BloqueTexto key={tx.id} C={C} t={tx} i={i} x={x} w={w} pps={pps} sel={sel?.tipo === 't' && sel.i === i}
                  onSel={() => { tocar(); setSel(sel?.tipo === 't' && sel.i === i ? null : { tipo: 't', i }); }}
                  onCambio={(j, cm) => { conHistorial(); cambiarTexto(j, cm, { hist: false, enviar: false }); }} onArrastre={onArrastre} onDesplazar={desplazar} />
              );
            })}
          </View>
          {/* zona después del final */}
          <View pointerEvents="none" style={[e.fin, { left: Math.max(GUTTER, xDe(total)), top: tituloAlto }]} />
          {/* etiquetas fijas */}
          <View pointerEvents="none" style={[e.gutter, { backgroundColor: '#0B0B13', borderColor: C.borde }]}>
            <View style={{ height: tituloAlto }} />
            <View style={{ height: altoFondo + 4, justifyContent: 'center', alignItems: 'center' }}><Text style={{ fontSize: 16 }}>🎞</Text></View>
            <View style={{ height: altoTexto + 6, justifyContent: 'center', alignItems: 'center' }}><Text style={{ fontSize: 16 }}>💬</Text></View>
          </View>
          {/* cursor */}
          <Cursor store={store} gutter={GUTTER} pps={pps} off={off} ancho={anchoTL} color={C.acento} />
        </View>
        <Text style={[e.pista, { color: C.suave }]}>
          {sel ? 'Arrastrá el bloque para moverlo · el borde blanco cambia la duración · el ícono de la izquierda, la transición'
            : 'Tocá un bloque para editarlo · deslizá para moverte · pellizcá para zoom · arrastrá la regla para ir'}
        </Text>

        {/* Inspector */}
        <ScrollView style={{ flex: 1 }} contentContainerStyle={{ padding: 14, paddingBottom: 90 }} keyboardShouldPersistTaps="handled" {...pausaAlScrollear}>
          {inspectorClip || inspectorTexto || (
            <View>
              <Text style={[e.titInsp, { color: C.texto }]}>Cómo se arma</Text>
              {[
                ['🎞', 'Fondo', 'Bloques uno detrás del otro: animaciones, tu dibujo, el reloj, la cuenta regresiva, un color o negro.'],
                ['💬', 'Texto', 'Mensajes que aparecen encima del fondo, en el momento que quieras y el tiempo que quieras.'],
                ['🌫️', 'Transiciones', 'Cada bloque entra con una transición. La zona rayada es lo que dura: arrastrá su ícono o elegí el tiempo exacto.'],
                ['⏱️', 'Tiempos', 'Desde una décima de segundo hasta 10 horas. Tocá cualquier duración para escribirla.'],
              ].map(([ic, ti, tx]) => (
                <View key={ti} style={[e.ayudaFila, { borderColor: C.borde }]}>
                  <Text style={{ fontSize: 22, width: 34 }}>{ic}</Text>
                  <View style={{ flex: 1 }}><Text style={{ color: C.texto, fontWeight: '800' }}>{ti}</Text><Text style={{ color: C.suave, marginTop: 2 }}>{tx}</Text></View>
                </View>
              ))}
            </View>
          )}
        </ScrollView>

        {/* Proyectos */}
        <Modal visible={verProyectos} transparent animationType="fade" onRequestClose={() => setVerProyectos(false)}>
          <TouchableOpacity activeOpacity={1} onPress={() => setVerProyectos(false)} style={e.velo}>
            <TouchableOpacity activeOpacity={1} style={[e.hoja, { backgroundColor: C.sup, borderColor: C.borde }]}>
              <Text style={[e.titInsp, { color: C.texto, marginBottom: 10 }]}>📁 Tus proyectos</Text>
              <ScrollView style={{ maxHeight: 360 }}>
                {proyectos.map((q) => (
                  <TouchableOpacity key={q.id} onPress={() => abrirProyecto(q.id === p.id ? p : q)} onLongPress={() => borrarProyecto(q)}
                    style={[e.proy, { borderColor: q.id === p.id ? C.acento : C.borde, backgroundColor: C.sup2 }]}>
                    <Text style={{ color: C.texto, fontWeight: '800', fontSize: 16 }}>🎬 {q.id === p.id ? p.nombre : q.nombre}</Text>
                    <Text style={{ color: C.suave, fontSize: 12 }}>{(q.id === p.id ? p : q).clips.length} bloques · {fmt(duracionTotal(q.id === p.id ? p : q), false)}</Text>
                  </TouchableOpacity>
                ))}
              </ScrollView>
              <Text style={{ color: C.suave, fontSize: 12, marginTop: 6 }}>Mantené apretado uno para borrarlo.</Text>
              <View style={[e.chips, { marginTop: 12 }]}>
                <TouchableOpacity onPress={nuevoProyecto} style={[e.accion, { backgroundColor: C.acento, borderColor: C.acento }]}><Text style={[e.accionTxt, { color: '#fff' }]}>＋ Nuevo</Text></TouchableOpacity>
                <TouchableOpacity onPress={duplicarProyecto} style={[e.accion, { borderColor: C.borde }]}><Text style={e.accionTxt}>⧉ Duplicar este</Text></TouchableOpacity>
              </View>
            </TouchableOpacity>
          </TouchableOpacity>
        </Modal>
      </View>
    </Modal>
  );
}

const e = StyleSheet.create({
  raiz: { flex: 1, paddingTop: 8 },
  encabezado: { flexDirection: 'row', alignItems: 'center', gap: 8, paddingHorizontal: 12, paddingBottom: 8 },
  icono: { width: 40, height: 40, borderRadius: 14, borderWidth: 1, alignItems: 'center', justifyContent: 'center', backgroundColor: '#111119' },
  iconoTxt: { color: '#F4F4FA', fontSize: 18, fontWeight: '800' },
  nombre: { fontSize: 19, fontWeight: '900' },
  nombreIn: { flex: 1, fontSize: 18, fontWeight: '900', borderWidth: 1, borderRadius: 12, paddingHorizontal: 10, height: 42 },
  monitor: { marginHorizontal: 12, borderRadius: 22, borderWidth: 1, padding: 12, flexDirection: 'row', alignItems: 'center' },
  marco: { padding: 6, backgroundColor: '#000', borderRadius: 12 },
  ctrl: { width: 46, height: 46, borderRadius: 23, borderWidth: 1, alignItems: 'center', justifyContent: 'center', backgroundColor: '#191924' },
  ctrlPlay: { width: 58, height: 58, borderRadius: 29, borderWidth: 0 },
  ctrlTxt: { color: '#fff', fontSize: 18 },
  herr: { flexDirection: 'row', alignItems: 'center', gap: 8, paddingHorizontal: 12, marginTop: 10 },
  btnAdd: { borderWidth: 1, borderRadius: 14, paddingHorizontal: 14, height: 40, justifyContent: 'center' },
  btnAddTxt: { fontWeight: '900', fontSize: 14 },
  tl: { marginHorizontal: 12, marginTop: 10, borderRadius: 16, borderWidth: 1, overflow: 'hidden' },
  regla: { position: 'absolute', top: 0, left: 0, right: 0, borderBottomWidth: 1, backgroundColor: '#101019' },
  marca: { color: '#8D8DA6', fontSize: 10, fontWeight: '700', marginLeft: 3, marginTop: -2 },
  gutter: { position: 'absolute', left: 0, top: 0, bottom: 0, width: 34, borderRightWidth: 1 },
  fin: { position: 'absolute', right: 0, bottom: 0, backgroundColor: 'rgba(255,255,255,.03)' },
  cursor: { position: 'absolute', top: 0, bottom: 0, width: 2, alignItems: 'center' },
  cursorCabeza: { width: 12, height: 12, borderRadius: 6, marginTop: 4 },
  bloque: { flex: 1, borderRadius: 9, paddingHorizontal: 6, paddingVertical: 5, overflow: 'hidden', marginHorizontal: .5 },
  bloqueTxt: { color: '#fff', fontWeight: '900', fontSize: 12 },
  bloqueSub: { color: 'rgba(255,255,255,.85)', fontWeight: '700', fontSize: 11, marginTop: 1 },
  rayado: { position: 'absolute', left: 0, top: 0, bottom: 0, backgroundColor: 'rgba(0,0,0,.35)', overflow: 'hidden' },
  raya: { position: 'absolute', top: -10, width: 2, height: 90, backgroundColor: 'rgba(255,255,255,.28)', transform: [{ rotate: '25deg' }] },
  asaDer: { position: 'absolute', right: -12, top: 0, bottom: 0, width: 26, alignItems: 'center', justifyContent: 'center', zIndex: 9 },
  asaIzq: { position: 'absolute', left: -12, top: 0, bottom: 0, width: 26, alignItems: 'center', justifyContent: 'center', zIndex: 9 },
  asaRaya: { width: 7, height: '70%', borderRadius: 4, backgroundColor: '#fff', borderWidth: 1, borderColor: '#000' },
  asaTr: { position: 'absolute', top: -2, width: 28, height: 22, borderRadius: 11, backgroundColor: '#22D3EE', alignItems: 'center', justifyContent: 'center', borderWidth: 2, borderColor: '#000', zIndex: 10 },
  pista: { fontSize: 11, marginHorizontal: 14, marginTop: 6, fontWeight: '600' },
  chips: { flexDirection: 'row', flexWrap: 'wrap', gap: 7, marginTop: 8 },
  chip: { paddingHorizontal: 12, paddingVertical: 9, borderRadius: 20, borderWidth: 1 },
  etq: { fontSize: 11, fontWeight: '900', letterSpacing: .9 },
  filaT: { flexDirection: 'row', alignItems: 'center', gap: 8, marginTop: 6 },
  masMenos: { width: 48, height: 48, borderRadius: 16, borderWidth: 1, alignItems: 'center', justifyContent: 'center', backgroundColor: '#191924' },
  masMenosTxt: { color: '#fff', fontSize: 24, fontWeight: '800' },
  valorT: { flex: 1, height: 48, borderRadius: 16, borderWidth: 1, alignItems: 'center', justifyContent: 'center', backgroundColor: '#0B0B14' },
  entrada: { width: 90, height: 42, borderWidth: 1, borderRadius: 14, paddingHorizontal: 12, fontSize: 17, fontWeight: '800', backgroundColor: '#0B0B14' },
  entradaTxt: { height: 50, borderWidth: 1, borderRadius: 14, paddingHorizontal: 14, fontSize: 18, fontWeight: '900', marginTop: 10, backgroundColor: '#0B0B14' },
  filaTitulo: { flexDirection: 'row', justifyContent: 'space-between', alignItems: 'center', marginTop: 12, gap: 8 },
  titInsp: { fontSize: 18, fontWeight: '900', flexShrink: 1 },
  animBtn: { width: 78, height: 74, borderRadius: 16, borderWidth: 1, alignItems: 'center', justifyContent: 'center', padding: 4 },
  ayuda: { fontSize: 12, marginTop: 6 },
  fila2: { flexDirection: 'row', alignItems: 'center', borderWidth: 1, borderRadius: 14, padding: 12, marginTop: 14 },
  accion: { borderWidth: 1, borderRadius: 14, paddingHorizontal: 12, paddingVertical: 10, backgroundColor: '#191924' },
  accionTxt: { color: '#F4F4FA', fontWeight: '800', fontSize: 13 },
  ayudaFila: { flexDirection: 'row', borderWidth: 1, borderRadius: 16, padding: 12, marginTop: 10 },
  velo: { flex: 1, backgroundColor: 'rgba(0,0,0,.6)', justifyContent: 'flex-end' },
  hoja: { borderTopLeftRadius: 24, borderTopRightRadius: 24, borderWidth: 1, padding: 18, paddingBottom: 30 },
  proy: { borderWidth: 1, borderRadius: 16, padding: 12, marginBottom: 8 },
});
