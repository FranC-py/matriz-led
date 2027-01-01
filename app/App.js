import React, { useEffect, useRef, useState, useCallback } from 'react';
import {
  View, Text, TouchableOpacity, ScrollView, StyleSheet, ActivityIndicator, Modal, Alert, Vibration, TextInput,
  StatusBar as RNStatusBar, AppState, PermissionsAndroid, Platform, Image,
} from 'react-native';
import { StatusBar } from 'expo-status-bar';
import Deslizador from './src/Deslizador';
import IconoPower from './src/IconoPower';
import { escuchar, buscarYConectar, desconectar, enviarConfig, actualizarFirmware, enviarProyecto } from './src/ble';
import { serializar } from './src/Editor';
import { fiestaAProyecto } from './src/fiestasDef';
import { buscarUltimaVersion, descargarFirmware, esMasNueva } from './src/firmware';
import { VERSION_APP, buscarActualizacionApp, instalarActualizacionApp, cancelarDescargaApp, borrarApkViejo } from './src/actualizarApp';
import { cargarAjustes, guardarAjustes } from './src/ajustes';
import DiagMic from './src/DiagMic';
import Calibracion from './src/Calibracion';
import AnioNuevo from './src/AnioNuevo';
import Gamepad from './src/Gamepad';
import { ESC, PESTANAS, FIESTAS, ANIMS, JUEGOS, PALETAS, COLORES_TEXTO, FONDOS, RAPIDOS, normalizarTexto, ESTADO_JUEGO, PRIMERA_MUSICAL, ROTACION, MODOS_TEXTO } from './src/panel';
import Pantalla, { pausaAlScrollear } from './src/Pantalla';
import Editor, { ESC_PROYECTO } from './src/Editor';
import { anotarConfig } from './src/espejo';
import Lienzo from './src/Lienzo';
import MiFiesta, { serializarFiesta } from './src/MiFiesta';
import Reloj from './src/Reloj';
import Rotacion, { formatoTiempo } from './src/Rotacion';
import { mostrarNotificacion, escucharNotificacion } from './modules/notificacion-matriz';

// Colores (los mismos que la página de los invitados)
const C = {
  fondo: '#07070D', sup: '#111119', sup2: '#191924', tarjeta: '#111119', borde: '#24243A', texto: '#F4F4FA', suave: '#8D8DA6',
  acento: '#FF2D95', acento2: '#22D3EE', verde: '#4ADE80', amarillo: '#FDE047', rojo: '#F43F5E',
};

// Nombres e íconos de los modos (por BLE viajan sin tildes)
const MODOS = {
  Color: ['Color', '🎨'], Respirar: ['Respirar', '🫧'], Arcoiris: ['Arcoíris', '🌈'], Vumetro: ['Vúmetro', '📊'],
  Pulso: ['Pulso', '💥'], Fuego: ['Fuego', '🔥'], Lluvia: ['Lluvia', '💧'], Chispas: ['Chispas', '✨'], Ondas: ['Ondas', '🌊'],
};

const PRESETS = [
  [255, 0, 0], [255, 80, 0], [255, 200, 0], [0, 255, 60], [0, 200, 255], [0, 40, 255], [140, 0, 255], [255, 0, 150], [255, 255, 255],
];
const TIEMPOS_AUTO = [[10, '10 s'], [30, '30 s'], [60, '1 min'], [120, '2 min']];
const TIMERS = [[0, 'No'], [15, '15m'], [30, '30m'], [60, '1 h'], [120, '2 h']];

const hueARgb = (h) => {
  const f = (n) => {
    const k = (n + h / 60) % 6;
    return Math.round(255 * (1 - Math.max(0, Math.min(k, 4 - k, 1))));
  };
  return [f(5), f(3), f(1)];
};
const rgbAHue = (r, g, b) => {
  const max = Math.max(r, g, b), min = Math.min(r, g, b), d = max - min;
  if (d === 0) return null;   // blanco o gris: no tiene tono
  let h;
  if (max === r) h = ((g - b) / d) % 6;
  else if (max === g) h = (b - r) / d + 2;
  else h = (r - g) / d + 4;
  return Math.round((h * 60 + 360) % 360);
};
const rgb = (r, g, b) => `rgb(${r},${g},${b})`;
const mb = (b) => (b / 1048576).toFixed(1).replace('.', ',');
const tocar = () => { try { Vibration.vibrate(12); } catch (e) {} };

// Pasar a la anterior / siguiente de lo que se está mostrando (lo usan la notificación y los botones ⏮ ⏭)
const calcularPaso = (c, paso, aj, nModos) => {
  const ciclo = (v, n) => (((v || 0) + paso) % n + n) % n;
  const esc = c.esc || 0;
  if (esc === ESC.FIESTA) return { fi: ciclo(c.fi, (aj.miFiesta || []).length ? 9 : 8) };
  if (esc === ESC.ANIM) return { an: ciclo(c.an, ANIMS.length) };
  if (esc === ESC.JUEGO) return { jg: ciclo(c.jg, JUEGOS.length) };
  if (esc === ESC.RELOJ) return { rm: c.rm ? 0 : 1 };
  if (esc === ESC.MENSAJE) { const l = aj.mensajes || []; if (!l.length) return { txt: normalizarTexto(RAPIDOS[ciclo(Math.max(0, RAPIDOS.map(normalizarTexto).indexOf(c.txt)), RAPIDOS.length)]) }; const i = l.indexOf(c.txt); return { txt: l[i < 0 ? 0 : ciclo(i, l.length)] }; }
  if (esc === ESC.BASICO) return { modo: ciclo(c.modo, Math.max(1, nModos)), auto: 0 };
  if (esc === 7) return { pjp: 0, pjz: 0 };   // editor: volver a empezar
  return { esc: ESC.ANIM, an: ciclo(c.an, ANIMS.length) };
};

const TEXTO_ESTADO = {
  inicio: 'Buscando...', buscando: 'Buscando la matriz...', conectando: 'Conectando...',
  conectada: 'Conectada', desconectada: 'Se desconectó, reconectando...', no_encontrada: 'No la encuentro, sigo buscando...',
  sin_bluetooth: 'Prendé el Bluetooth', error: 'Error de conexión, reintentando...',
};


function Chip({ texto, activo, onPress, color }) {
  return (
    <TouchableOpacity onPress={() => { tocar(); onPress(); }} style={[e.chip, activo && e.chipActivo]}>
      {color && <View style={[e.chipColor, { backgroundColor: color }]} />}
      <Text style={[e.chipTxt, activo && { color: C.texto }]}>{texto}</Text>
    </TouchableOpacity>
  );
}

function ChipW({ texto, activo, onPress }) {
  return (
    <TouchableOpacity onPress={() => { tocar(); onPress(); }} style={[e.chipW, activo && e.chipActivo]}>
      <Text style={[e.chipTxt, activo && { color: C.texto }]}>{texto}</Text>
    </TouchableOpacity>
  );
}

function Interruptor({ valor, onPress }) {
  return (
    <TouchableOpacity onPress={() => { tocar(); onPress(); }} style={[e.switch, valor ? { backgroundColor: C.acento } : null]}>
      <View style={[e.switchBola, valor ? { alignSelf: 'flex-end' } : null]} />
    </TouchableOpacity>
  );
}

// Grilla de opciones con ícono (fiestas, animaciones, juegos)
function Opciones({ lista, elegido, onElegir, columnas = 3 }) {
  return (
    <View style={e.grilla}>
      {lista.map(([nombre, icono], i) => (
        <TouchableOpacity key={i} style={[e.opcion, { width: columnas === 2 ? '48.8%' : '31.8%' }, elegido === i && e.opcionElegida]}
          onPress={() => { tocar(); onElegir(i); }}>
          <Text style={e.opcionIco}>{icono}</Text>
          <Text style={[e.opcionTxt, { textAlign: 'center', paddingHorizontal: 4 }, elegido === i && { color: C.texto }]} numberOfLines={2}>{nombre}</Text>
        </TouchableOpacity>
      ))}
    </View>
  );
}

function Tarjeta({ titulo, derecha, children }) {
  return (
    <View style={e.tarjeta}>
      <View style={e.filaTitulo}>
        <Text style={e.tituloTarjeta}>{titulo}</Text>
        {typeof derecha === 'string' ? <Text style={e.valor}>{derecha}</Text> : derecha}
      </View>
      {children}
    </View>
  );
}

export default function App() {
  const [estado, setEstado] = useState('inicio');
  const [config, setConfig] = useState({
    on: 1, bri: 80, modo: 0, r: 255, g: 0, b: 120, vel: 5, auto: 0, aseg: 30, sens: 50, tmr: 0, ant: 0,
    esc: 0, fi: 1, an: 4, jg: 0, pal: 0, mus: 0, tc: 0, tf: 0, txt: 'MODO FIESTA ON', rot: 0, tm: 0, rm: 0, cd: 0, ctx: 'FELIZ 2027', inv: 1, tt: 120,
  });
  const [texto, setTexto] = useState('');
  const [modos, setModos] = useState([]);
  const [version, setVersion] = useState('--');
  const [tele, setTele] = useState(null);
  const teleRef = useRef(null);       // telemetría completa (llega 3 veces por segundo)
  const teleClave = useRef('');
  const [hue, setHue] = useState(0);
  const arrastrandoHue = useRef(false);
  const [ajustes, setAjustes] = useState({ escenas: [], powerbankMah: 10000, mensajes: [], dibujos: [], lienzo: '', miFiesta: [], boliche: false });
  const [act, setAct] = useState(null);   // ventana de actualizaciones
  const [mic, setMic] = useState(null);
  const [verMic, setVerMic] = useState(false);
  const [seccion, setSeccion] = useState(null);       // sección que mirás (null = la que está en la matriz)
  const [verAjustes, setVerAjustes] = useState(false);
  const [verEditor, setVerEditor] = useState(false);
  const [verCal, setVerCal] = useState(false);
  const [fiestaVista, setFiestaVista] = useState(null);   // fiesta elegida en la lista (también si es tu versión)
  const verAjustesRef = useRef(false);
  verAjustesRef.current = verAjustes;

  useEffect(() => { borrarApkViejo(); }, []);   // libera los ~25 MB del instalador de la actualización anterior

  useEffect(() => {
    escuchar((ev) => {
      if (ev.estado) setEstado(ev.estado);
      if (ev.config) setConfig((c) => ({ ...c, ...ev.config }));
      if (ev.modos) setModos(ev.modos);
      if (ev.version) { setVersion(ev.version); if (ajustesRef.current.versionPlaca !== ev.version) cambiarAjustes({ versionPlaca: ev.version }); }
      if (ev.tele) {
        // Solo se redibuja la app si cambió algo que se muestra (antes se redibujaba todo 3 veces por segundo)
        const t = ev.tele; teleRef.current = t;
        const clave = [t.es, t.fi, t.it, t.gs, t.pts, t.rec, t.m, t.gq, t.gt, t.gj, t.gn, (t.es === 0 || t.es === undefined) ? (t.colores || []).join() : '', verAjustesRef.current ? `${Math.round((t.ma || 0) / 50)}|${t.lim}` : ''].join('|');
        if (clave !== teleClave.current) { teleClave.current = clave; setTele(t); }
      }
      if (ev.mic) setMic(ev.mic);
    });
    cargarAjustes().then((a) => {
      setAjustes((x) => ({ ...x, ...a }));
      // Sin conexión se arranca con lo último que tenía la matriz (y el simulador también)
      if (a && a.ultimaConfig && estadoRef.current !== 'conectada') {
        setConfig((c) => ({ ...c, ...a.ultimaConfig }));
        anotarConfig(a.ultimaConfig, true);
      }
    });
    buscarYConectar();
    return () => { desconectar(); };
  }, []);

  // La perilla de color sigue al color real de la tira
  useEffect(() => {
    if (arrastrandoHue.current) return;
    const h = rgbAHue(config.r, config.g, config.b);
    if (h !== null) setHue(h);
  }, [config.r, config.g, config.b]);

  const cambiar = useCallback((cambios) => {
    setConfig((c) => ({ ...c, ...cambios }));
    enviarConfig(cambios);
  }, []);

  const ajustesRef = useRef(ajustes);
  ajustesRef.current = ajustes;
  const timerConfig = useRef(null);
  useEffect(() => {
    clearTimeout(timerConfig.current);
    timerConfig.current = setTimeout(() => {
      const { hora, pv, diag, cal, ...guardable } = config;
      cambiarAjustes({ ultimaConfig: guardable });
    }, 3000);
  }, [config]); // eslint-disable-line
  const cambiarAjustes = (nuevos) => {
    const a = { ...ajustesRef.current, ...nuevos };
    ajustesRef.current = a;
    setAjustes(a);
    guardarAjustes(a);
  };
  // ---- Notificación fija con botones (manejar la matriz sin abrir la app) ----
  const configRef = useRef(config);
  configRef.current = config;
  const estadoRef = useRef(estado);
  estadoRef.current = estado;
  const otaCorriendo = useRef(false);
  const versionRef = useRef(version);
  versionRef.current = version;
  const modosRef = useRef(modos);
  modosRef.current = modos;
  const notifCerrada = useRef(false);
  const notifLista = useRef(false);   // se muestra después de la primera conexión
  const nombreActual = (c) => {
    switch (c.esc || 0) {
      case ESC.FIESTA: return c.fi === 8 ? '🎉 Mi fiesta' : `${FIESTAS[c.fi]?.[1] || '🎉'} ${FIESTAS[c.fi]?.[0] || 'Fiesta'}`;
      case ESC.MENSAJE: return `💬 ${(c.txt || '').replace(/\^/g, 'Ñ').replace(/\*/g, '❤')}`;
      case ESC.ANIM: return `${ANIMS[c.an]?.[1] || '✨'} ${ANIMS[c.an]?.[0] || 'Animación'}`;
      case ESC.JUEGO: return `${JUEGOS[c.jg]?.[1] || '🎮'} ${JUEGOS[c.jg]?.[0] || 'Juego'}`;
      case ESC.DIBUJO: return '🎨 Dibujo';
      case ESC.RELOJ: return c.rm ? '⏳ Cuenta regresiva' : '⏰ Reloj';
      case 7: { const a = ajustesRef.current; const q = (a.proyectos || []).find((x) => x.id === a.proyectoId); return `🎬 ${q ? q.nombre : 'Editor'}`; }
      default: { const m = modosRef.current[c.modo]; const n = m && MODOS[m.nombre]; return n ? `${n[1]} ${n[0]}` : 'Básico'; }
    }
  };
  const actualizarNotif = (c = configRef.current) => {
    if (!notifLista.current || notifCerrada.current) return;
    const con = estadoRef.current === 'conectada';
    const titulo = con ? (c.on ? nombreActual(c) : 'Matriz apagada') : 'Matriz LED · buscando…';
    const texto = con ? `Brillo ${Math.round((c.bri / 255) * 100)}%  ·  tocá para abrir la app` : 'Se reconecta sola cuando la tengas cerca';
    mostrarNotificacion(titulo, texto, !!c.on && con);
  };
  useEffect(() => {
    if (estado === 'conectada' && !notifLista.current) {
      notifLista.current = true;
      if (Platform.OS === 'android' && Platform.Version >= 33) {
        PermissionsAndroid.request('android.permission.POST_NOTIFICATIONS').then(() => actualizarNotif()).catch(() => {});
      }
    }
    actualizarNotif();
  }, [estado, config.on, config.bri, config.esc, config.fi, config.an, config.jg, config.modo, config.txt, config.rm, modos]);
  useEffect(() => {
    const quitar = escucharNotificacion((accion) => {
      const c = configRef.current;
      if (accion === 'cerrar') { notifCerrada.current = true; return; }
      if (estadoRef.current !== 'conectada') return;
      let cambios = null;
      const paso = accion === 'siguiente' ? 1 : accion === 'anterior' ? -1 : 0;
      const ciclo = (v, n) => (((v || 0) + paso) % n + n) % n;
      if (accion === 'onoff') cambios = { on: c.on ? 0 : 1 };
      else if (accion === 'mas' || accion === 'menos') cambios = { bri: Math.max(5, Math.min(255, (c.bri || 0) + (accion === 'mas' ? 26 : -26))), on: 1 };
      else if (paso) cambios = calcularPaso(c, paso, ajustesRef.current, modosRef.current.length);
      if (!cambios) return;
      const nueva = { ...c, ...cambios };
      configRef.current = nueva;
      setConfig(nueva);
      enviarConfig(cambios);
      actualizarNotif(nueva);
    });
    // Al volver a la app, si la habías cerrado desde la notificación, vuelve a aparecer
    const sub = AppState.addEventListener('change', (st) => {
      if (st === 'active') { notifCerrada.current = false; actualizarNotif(); }
    });
    return () => { quitar(); sub.remove(); };
  }, []);

  // El dibujo se guarda en el celu un rato después de dejar de pintar
  const timerLienzo = useRef(null);
  const lienzoPend = useRef(null);
  const guardarLienzo = () => {
    clearTimeout(timerLienzo.current);
    timerLienzo.current = setTimeout(() => { if (lienzoPend.current) cambiarAjustes({ lienzo: lienzoPend.current }); }, 1500);
  };

  const conectada = estado === 'conectada';
  const prendida = !!config.on;
  const activa = prendida;   // sin conexión también se puede armar todo (se manda al conectar)
  const modoElegido = modos[config.modo];
  const modoVisible = tele && typeof tele.m === 'number' ? tele.m : config.modo;
  const en = (campo) => config.auto || !modoElegido || modoElegido[campo];
  const colorActual = rgb(config.r, config.g, config.b);
  const versionEf = version !== '--' ? version : (ajustes.versionPlaca || '1.10.7');   // sin conexión: la última que vimos
  const soportaPanel = !esMasNueva('1.7.0', versionEf);   // firmware 1.7.0 o más nuevo
  const soporta18 = !esMasNueva('1.8.0', versionEf);      // dibujo, reloj, vista en vivo...
  const soporta191 = !esMasNueva('1.9.4', versionEf);       // invitados que juegan por WiFi (QR)
  const soportaEditor = !esMasNueva('1.10.0', versionEf);   // editor tipo video
  const soporta111 = !esMasNueva('1.11.0', versionEf) || version === '--';   // Año Nuevo automático
  const mensajes = ajustes.mensajes || [];
  const miFiesta = ajustes.miFiesta || [];
  const guardarMensaje = () => {
    const t = normalizarTexto(texto || config.txt);
    if (!t || mensajes.includes(t)) return;
    tocar();
    cambiarAjustes({ mensajes: [...mensajes, t].slice(-20) });
  };
  const borrarMensaje = (t) => Alert.alert('Borrar mensaje', `¿Borrar "${t.replace(/\^/g, 'Ñ')}"?`, [
    { text: 'Cancelar', style: 'cancel' },
    { text: 'Borrar', style: 'destructive', onPress: () => cambiarAjustes({ mensajes: mensajes.filter((m) => m !== t) }) },
  ]);
  // ---- Fiestas editadas: cada fiesta se puede abrir en el Editor; la versión tuya se reproduce en su lugar ----
  const fiestasEditadas = ajustes.fiestasEditadas || {};
  const proyectoDe = (fi) => (ajustes.proyectos || []).find((q) => q.id === fiestasEditadas[fi]);
  const reproducirProyecto = (q) => {
    cambiarAjustes({ proyectoId: q.id });
    enviarProyecto(serializar(q), 0, false).then(() => cambiar({ esc: 7, on: 1 }));
  };
  const elegirFiesta = (i) => {
    if (i === 8) return miFiesta.length ? mostrarMiFiesta() : cambiar({ fi: 8 });
    const q = proyectoDe(i);
    setFiestaVista(i);
    if (q) reproducirProyecto(q); else cambiar({ fi: i, esc: ESC.FIESTA });
  };
  const editarFiesta = (i) => {
    tocar();
    let q = proyectoDe(i);
    if (!q) {
      q = fiestaAProyecto(i, `${FIESTAS[i][1]} ${FIESTAS[i][0]}`);
      guardarProyecto(q, q.id);
      cambiarAjustes({ fiestasEditadas: { ...(ajustesRef.current.fiestasEditadas || {}), [i]: q.id } });
    } else cambiarAjustes({ proyectoId: q.id });
    setVerEditor(true);
  };
  const volverAOriginal = (i) => {
    tocar();
    const m = { ...fiestasEditadas }; delete m[i];
    cambiarAjustes({ fiestasEditadas: m });
    cambiar({ fi: i, esc: ESC.FIESTA });
  };
  const mostrarMiFiesta = () => cambiar({ pl: serializarFiesta(miFiesta), fi: 8, esc: ESC.FIESTA });
  const nombreItemPropio = (i) => { const it = miFiesta[i]; return !it ? '' : it.t === 'a' ? ANIMS[it.id]?.[0] : `"${it.txt}"`; };
  const esc = soportaPanel ? (config.esc || 0) : ESC.BASICO;
  const mostrarTexto = () => {
    const t = normalizarTexto(texto || config.txt);
    if (!t) return;
    tocar();
    cambiar({ esc: ESC.MENSAJE, txt: t });
  };

  // ---- Escenas ----
  const guardarEscena = () => {
    if (ajustes.escenas.length >= 8) return Alert.alert('Escenas', 'Podés guardar hasta 8. Mantené apretada una para borrarla.');
    const { on, bri, modo, r, g, b, vel, auto, aseg, sens } = config;
    const nombre = (MODOS[modos[modo]?.nombre] || [modos[modo]?.nombre || 'Escena'])[0];
    tocar();
    cambiarAjustes({ escenas: [...ajustes.escenas, { nombre: config.auto ? 'Automático' : nombre, on, bri, modo, r, g, b, vel, auto, aseg, sens, sens100: 1 }] });
  };
  const aplicarEscena = (s) => {
    const { nombre, ...valores } = s;
    if (valores.sens && valores.sens <= 10 && !s.sens100) valores.sens = valores.sens * 10;   // escenas viejas (escala 1-10)
    cambiar({ ...valores, on: 1 });
  };
  const borrarEscena = (i) => {
    Alert.alert('Borrar escena', `¿Borrar "${ajustes.escenas[i].nombre}"?`, [
      { text: 'Cancelar', style: 'cancel' },
      { text: 'Borrar', style: 'destructive', onPress: () => cambiarAjustes({ escenas: ajustes.escenas.filter((_, j) => j !== i) }) },
    ]);
  };

  // ---- Actualizaciones (firmware y app juntas) ----
  const buscarActualizaciones = async () => {
    setAct({ fase: 'buscando' });
    try {
      const [fw, app] = await Promise.all([
        buscarUltimaVersion().catch((e) => ({ error: e.message })),
        buscarActualizacionApp().catch((e) => ({ hay: false, error: e.message })),
      ]);
      const fwOk = fw && !fw.error ? fw : null;
      const fwNueva = fwOk && conectada && esMasNueva(fwOk.version, version) ? fwOk : null;
      const errores = [fw && fw.error ? `firmware: ${fw.error}` : '', app.error ? `app: ${app.error}` : ''].filter(Boolean).join(' · ');
      setAct({ fase: 'lista', fw: fwNueva, fwRemota: fwOk, app: app.hay ? app : null, errores });
    } catch (err) {
      setAct({ fase: 'mensaje', mensaje: `No pude buscar: ${err.message}. ¿Tenés internet?` });
    }
  };

  const instalarFirmware = async (info) => {
    otaCorriendo.current = true;
    try {
      setAct({ fase: 'pasando', paso: '1 de 2', progreso: 0, mensaje: 'Descargando el firmware...' });
      // Placa 1.11.1+: se manda comprimido (~40% menos para pasar). Las 1.10.x se reiniciaban a veces
      // descomprimiendo (poca memoria en la tarea), así que a esas se les manda sin comprimir.
      const comprimido = !!info.urlZ && !esMasNueva('1.11.1', version);
      // Si la placa se reinicia en el medio, esperar a que vuelva a conectarse (hasta 60 s) antes de reintentar
      const esperarConexion = async () => {
        const hasta = Date.now() + 60000;
        await new Promise((r) => setTimeout(r, 4000));
        while (estadoRef.current !== 'conectada' && Date.now() < hasta) await new Promise((r) => setTimeout(r, 1000));
        if (estadoRef.current !== 'conectada') throw new Error('la matriz no volvió a conectarse');
        await new Promise((r) => setTimeout(r, 3500));   // que termine de prepararse (y lea la versión)
      };
      const bajar = (url, tam) => descargarFirmware(url, (b, t) =>
        setAct((o) => ({ ...o, progreso: t ? Math.round((b / t) * 100) : 0, detalle: `${mb(b)}${t ? ` de ${mb(t)}` : ''} MB` })), tam);
      const pasar = (bytes, final, lento) => actualizarFirmware(bytes, (p) => setAct((o) => ({ ...o, progreso: p, detalle: `${mb((bytes.byteLength * p) / 100)} de ${mb(bytes.byteLength)} MB` })), final, lento);
      const t0 = Date.now();
      const bytes = await bajar(comprimido ? info.urlZ : info.url, comprimido ? info.tamanoZ : info.tamano);
      // El WiFi de los amigos le come memoria a la placa y la actualización no arranca: se apaga mientras tanto
      const invAntes = configRef.current ? configRef.current.inv : 1;
      if (invAntes) {
        setAct({ fase: 'pasando', paso: '2 de 2', progreso: 0, detalle: '', mensaje: 'Apagando el WiFi de los amigos para hacer lugar...' });
        await enviarConfig({ inv: 0 });
        await new Promise((r) => setTimeout(r, 3000));
        // Cuando todo termina (bien o mal) y vuelve a estar conectada, lo prende de nuevo
        (async () => {
          const hasta = Date.now() + 5 * 60000;
          await new Promise((r) => setTimeout(r, 20000));
          while (Date.now() < hasta) {
            if (estadoRef.current === 'conectada' && !otaCorriendo.current) { await new Promise((r) => setTimeout(r, 10000)); if (estadoRef.current === 'conectada') { enviarConfig({ inv: invAntes }); return; } }
            await new Promise((r) => setTimeout(r, 2000));
          }
        })();
      }
      setAct({ fase: 'pasando', paso: '2 de 2', progreso: 0, detalle: '', mensaje: 'Pasando a la placa por Bluetooth... no te alejes' });
      // Hasta 3 intentos: si se corta (la placa se reinició o se perdió el Bluetooth), espera a que
      // vuelva a conectarse y reintenta sin comprimir. La placa sigue con su versión hasta que termina bien.
      let datos = bytes, final = comprimido ? info.tamano : 0;
      for (let intento = 1; ; intento++) {
        try { await pasar(datos, final, intento > 1); break; }
        catch (e) {
          // Si se cortó justo al terminar, puede que sí se haya instalado: la placa reinicia con la nueva
          if (e.etapa === 'terminar') {
            setAct({ fase: 'pasando', paso: '2 de 2', progreso: 100, detalle: '', mensaje: 'Se cortó al terminar. Esperando que la matriz reinicie para ver si quedó...' });
            try { await esperarConexion(); } catch (e2) {}
            if (versionRef.current === info.version) break;
          }
          if (intento >= 3) throw e;
          setAct({ fase: 'pasando', paso: '2 de 2', progreso: 0, detalle: '', mensaje: `Se cortó (${e.message}). Esperando que la matriz vuelva para reintentar (${intento + 1} de 3)...` });
          await esperarConexion();
          if (final) { datos = await bajar(info.url, info.tamano); final = 0; }
          setAct({ fase: 'pasando', paso: '2 de 2', progreso: 0, detalle: '', mensaje: `Pasando a la placa por Bluetooth (intento ${intento + 1} de 3)... no te alejes` });
        }
      }
      info.segundos = Math.round((Date.now() - t0) / 1000);
      setAct({ fase: 'mensaje', mensaje: `Listo: firmware v${info.version} instalado en ${info.segundos} s. La placa se reinicia y se reconecta sola.` });
    } catch (err) {
      setAct({ fase: 'mensaje', mensaje: `Falló: ${err.message}. La placa sigue con la versión anterior.` });
    }
    otaCorriendo.current = false;
  };

  // Mantener apretado "App" 1,5 s: reinstala la última versión publicada aunque no sea más nueva (para pruebas)
  const forzarApp = async () => {
    try {
      const info = await buscarActualizacionApp();
      if (info?.url) instalarApp(info);
    } catch (err) {}
  };

  const instalarApp = async (info) => {
    try {
      setAct({ fase: 'pasando', progreso: 0, cancelable: true, mensaje: 'Descargando la app nueva...' });
      await instalarActualizacionApp(info.url, info.tamano, (b, t) =>
        setAct((o) => ({ ...o, progreso: t ? Math.round((b / t) * 100) : 0, detalle: `${mb(b)}${t ? ` de ${mb(t)}` : ''} MB` })));
      setAct({ fase: 'mensaje', mensaje: 'Tocá "Instalar" en la ventana de Android. Si te pide permiso para instalar apps de esta fuente, activalo y volvé.' });
    } catch (err) {
      setAct({ fase: 'mensaje', mensaje: `Falló la descarga: ${err.message}` });
    }
  };

  const textoEstado = conectada ? (prendida ? 'Conectada' : 'Apagada') : (TEXTO_ESTADO[estado] || estado);
  const colorPunto = conectada ? (prendida ? C.verde : C.suave) : (estado === 'buscando' || estado === 'conectando' || estado === 'inicio') ? C.amarillo : C.rojo;
  const vista = seccion ?? esc;   // qué sección se ve abajo (Invitados no cambia la matriz)
  const brillo = Math.round((config.bri / 255) * 100);
  const elegirSeccion = (id) => {
    tocar();
    if (id === 'inv') { setSeccion('inv'); return; }
    if ((id !== ESC.BASICO && !soportaPanel) || (id >= ESC.DIBUJO && !soporta18)) {
      Alert.alert('Actualizá la placa', `Esto necesita el firmware ${id >= ESC.DIBUJO ? '1.8.0' : '1.7.0'}. Tocá ⚙️ arriba y "Buscar actualizaciones".`);
      return;
    }
    setSeccion(id);
    cambiar({ esc: id, on: 1 });
  };
  const abrirEditor = () => {
    tocar();
    if (!soportaEditor) { Alert.alert('Actualizá la placa', 'El editor necesita el firmware 1.10.0. Tocá ⚙️ arriba y "Buscar actualizaciones".'); return; }
    setVerEditor(true);
  };
  const guardarProyecto = (q, idNuevo, borrarId) => {
    let l = ajustesRef.current.proyectos || [];
    if (q) l = l.some((x) => x.id === q.id) ? l.map((x) => (x.id === q.id ? q : x)) : [...l, q];
    if (borrarId) l = l.filter((x) => x.id !== borrarId);
    cambiarAjustes({ proyectos: l, proyectoId: idNuevo || ajustesRef.current.proyectoId || (q && q.id) });
  };
  const pasar = (paso) => { tocar(); const cm = calcularPaso(config, paso, ajustes, modos.length); if (cm) cambiar({ ...cm, on: 1 }); };
  const PaletaColor = () => (
    <>
      <View style={e.presets}>
        {PRESETS.map(([r, g, b], i) => (
          <TouchableOpacity key={i} onPress={() => { tocar(); cambiar({ r, g, b }); }}
            style={[e.preset, { backgroundColor: rgb(r, g, b) }, r === config.r && g === config.g && b === config.b && e.presetActivo]} />
        ))}
      </View>
      <Deslizador
        valor={hue} min={0} max={359}
        onCambio={(h) => { arrastrandoHue.current = true; setHue(h); const [r, g, b] = hueARgb(h); cambiar({ r, g, b }); }}
        onSoltar={() => { arrastrandoHue.current = false; }}
        fondo={Array.from({ length: 60 }, (_, i) => { const [r, g, b] = hueARgb(i * 6); return <View key={i} style={{ flex: 1, backgroundColor: rgb(r, g, b) }} />; })}
      />
    </>
  );

  return (
    <View style={e.pantalla}>
      <StatusBar style="light" />
      {/* (sin el halo de fondo: era una capa grande semitransparente que la GPU redibujaba en cada cuadro) */}
      <ScrollView contentContainerStyle={e.contenido} showsVerticalScrollIndicator={false} {...pausaAlScrollear}>

        {/* ---------- Encabezado ---------- */}
        <View style={e.encabezado}>
          <View style={{ flex: 1 }}>
            <Text style={e.marca}>MATRIZ LED</Text>
            <TouchableOpacity onPress={() => (conectada ? null : buscarYConectar())} disabled={conectada} style={e.pildora}>
              <View style={[e.punto, { backgroundColor: colorPunto, shadowColor: colorPunto }]} />
              <Text style={e.estado} numberOfLines={1}>{textoEstado}</Text>
              {(estado === 'buscando' || estado === 'conectando') && <ActivityIndicator size="small" color={C.suave} style={{ marginLeft: 6 }} />}
            </TouchableOpacity>
          </View>
          <TouchableOpacity style={e.iconoBtn} onPress={() => { tocar(); setVerAjustes(true); }}><Text style={e.iconoTxt}>⚙️</Text></TouchableOpacity>
          <TouchableOpacity style={[e.iconoBtn, ajustes.boliche && { borderColor: C.acento2 }]} onPress={() => { tocar(); cambiarAjustes({ boliche: !ajustes.boliche }); }}>
            <Text style={e.iconoTxt}>{ajustes.boliche ? '🌙' : '☀️'}</Text>
          </TouchableOpacity>
          <TouchableOpacity
            style={[e.power, activa && { backgroundColor: C.acento, borderColor: C.acento, shadowColor: C.acento, elevation: 12 }]}
            onPress={() => { tocar(); cambiar({ on: prendida ? 0 : 1 }); }}>
            <IconoPower color={activa ? '#fff' : C.texto} fondo={activa ? C.acento : C.sup} tam={26} />
          </TouchableOpacity>
        </View>

        {/* ---------- Lo que se ve ahora: vista en vivo + controles rápidos ---------- */}
        {(
          <View style={e.hero}>
            {!conectada && (
              <View style={e.sinConexion}>
                {(estado === 'buscando' || estado === 'conectando' || estado === 'inicio' || estado === 'desconectada') && <ActivityIndicator color={C.amarillo} size="small" />}
                <Text style={e.sinConexionTxt} numberOfLines={2}>{TEXTO_ESTADO[estado] || 'Buscando la matriz…'} Mientras, armá todo acá: se manda solo al conectar.</Text>
                {(estado === 'no_encontrada' || estado === 'error' || estado === 'sin_bluetooth') && (
                  <TouchableOpacity onPress={buscarYConectar} style={e.sinConexionBtn}><Text style={{ color: C.texto, fontWeight: '800', fontSize: 12 }}>Buscar</Text></TouchableOpacity>
                )}
              </View>
            )}
            <View style={e.heroFila}>
              <View style={e.marco}>
                {soporta18 ? <Pantalla ancho={120} prendida={prendida} vivo={conectada} activo={!verEditor} /> : (
                  <View style={{ width: 120, height: 160, flexDirection: 'row', flexWrap: 'wrap' }}>
                    {(prendida && tele?.colores?.length ? tele.colores : Array(12).fill('#1E1E28')).map((c, i) => <View key={i} style={{ width: 40, height: 40, padding: 3 }}><View style={{ flex: 1, borderRadius: 8, backgroundColor: c }} /></View>)}
                  </View>
                )}
              </View>
              <View style={e.heroInfo}>
                <Text style={e.heroEtq}>{!conectada ? 'SIMULADA EN EL CELU' : prendida ? 'EN LA MATRIZ' : 'APAGADA'}</Text>
                <Text style={e.heroNombre} numberOfLines={3}>{nombreActual(config)}</Text>
                {esc === ESC.JUEGO && tele?.es === ESC.JUEGO && <Text style={e.heroSub}>{tele.gs === 2 ? `${tele.pts ?? 0} puntos` : `récord ${tele.rec ?? 0}`}</Text>}
                {esc === ESC.FIESTA && tele?.es === ESC.FIESTA && (FIESTAS[tele.fi] || (tele.fi === 8 && miFiesta.length)) ? (
                  <Text style={e.heroSub} numberOfLines={1}>{tele.fi === 8 ? nombreItemPropio(tele.it ?? 0) : FIESTAS[tele.fi][2][tele.it ?? 0]}</Text>) : null}
                <View style={e.pasos}>
                  <TouchableOpacity style={e.pasoBtn} onPress={() => pasar(-1)}><Text style={e.pasoTxt}>⏮</Text></TouchableOpacity>
                  <TouchableOpacity style={e.pasoBtn} onPress={() => pasar(1)}><Text style={e.pasoTxt}>⏭</Text></TouchableOpacity>
                </View>
              </View>
            </View>
            <View style={[e.filaBrillo, !activa && { opacity: .4 }]} pointerEvents={activa ? 'auto' : 'none'}>
              <Text style={e.sol}>🔅</Text>
              <View style={{ flex: 1 }}><Deslizador valor={config.bri} min={5} max={255} onCambio={(v) => cambiar({ bri: v })} colorRelleno={C.acento} /></View>
              <Text style={e.brilloNum}>{brillo}%</Text>
            </View>
          </View>
        )}

        {/* ---------- Editor ---------- */}
        <TouchableOpacity style={[e.editorBtn, esc === 7 && { borderColor: C.acento }]} onPress={abrirEditor} activeOpacity={0.8}>
          <Text style={{ fontSize: 30 }}>🎬</Text>
          <View style={{ flex: 1, marginLeft: 12 }}>
            <Text style={e.editorTit}>Editor</Text>
            <Text style={e.editorSub} numberOfLines={1}>{esc === 7 ? `En la matriz: ${nombreActual(config).slice(3)}` : 'Armá tu show: bloques, textos y transiciones'}</Text>
          </View>
          <Text style={{ color: C.acento, fontSize: 22, fontWeight: '900' }}>›</Text>
        </TouchableOpacity>

        {/* ---------- Qué mostrar ---------- */}
        <View style={e.secciones}>
          {[...PESTANAS, ['inv', '📲 Amigos']].map(([id, nombre]) => {
            const [ico, ...resto] = nombre.split(' ');
            const activo = vista === id, enMatriz = id === esc;
            return (
              <TouchableOpacity key={id} style={[e.seccion, activo && e.seccionActiva]} onPress={() => elegirSeccion(id)}>
                <Text style={e.seccionIco}>{ico}</Text>
                <Text style={[e.seccionTxt, activo && { color: C.texto }]} numberOfLines={1}>{id === 'inv' ? 'Amigos' : resto.join(' ')}</Text>
                {enMatriz && id !== 'inv' && <View style={e.seccionPunto} />}
              </TouchableOpacity>
            );
          })}
        </View>

        <View style={[!activa && vista !== 'inv' && { opacity: 0.35 }]} pointerEvents={activa || vista === 'inv' ? 'auto' : 'none'}>

          {vista === 7 && (
            <Tarjeta titulo="🎬 Tu show está en la matriz">
              <Text style={{ color: C.suave, marginBottom: 10 }}>Se está reproduciendo el proyecto del editor. Elegí otra sección para cambiar, o abrí el editor para seguir armándolo.</Text>
              <TouchableOpacity style={[e.editorBtn, { marginBottom: 0, justifyContent: 'center' }]} onPress={abrirEditor}><Text style={e.editorTit}>Abrir el editor</Text></TouchableOpacity>
            </Tarjeta>
          )}
          {vista === ESC.BASICO && (<>
            <Tarjeta titulo="Efectos" derecha={config.auto ? <Text style={[e.valor, { color: C.acento2 }]}>automático</Text> : undefined}>
              <View style={e.grilla}>
                {modos.map((m) => {
                  const [nombre, icono] = MODOS[m.nombre] || [m.nombre, '•'];
                  const elegido = m.id === config.modo && !config.auto;
                  const viendo = config.auto && m.id === modoVisible;
                  return (
                    <TouchableOpacity key={m.id} style={[e.opcion, elegido && e.opcionElegida, viendo && e.opcionViendo]}
                      onPress={() => { tocar(); cambiar({ modo: m.id, auto: 0 }); }}>
                      <Text style={e.opcionIco}>{icono}</Text>
                      <Text style={[e.opcionTxt, (elegido || viendo) && { color: C.texto }]}>{nombre}</Text>
                      {m.usaMic && <Text style={e.mic}>🎤</Text>}
                    </TouchableOpacity>
                  );
                })}
              </View>
              <View style={[e.filaEntre, { marginTop: 14 }]}>
                <View style={{ flex: 1 }}><Text style={e.etiqueta}>Cambiar solo</Text><Text style={e.ayuda}>Va pasando por todos los efectos.</Text></View>
                <Interruptor valor={!!config.auto} onPress={() => cambiar({ auto: config.auto ? 0 : 1 })} />
              </View>
              {!!config.auto && <View style={e.chipsWrap}>{TIEMPOS_AUTO.map(([sg, t]) => <ChipW key={sg} texto={t} activo={config.aseg === sg} onPress={() => cambiar({ aseg: sg })} />)}</View>}
            </Tarjeta>
            {en('usaColor') && <Tarjeta titulo="Color" derecha={<View style={[e.muestra, { backgroundColor: colorActual }]} />}><PaletaColor /></Tarjeta>}
            {en('usaVel') && (
              <Tarjeta titulo="Velocidad" derecha={`${config.vel}`}>
                <Deslizador valor={config.vel} min={1} max={10} onCambio={(v) => cambiar({ vel: v })} colorRelleno={C.acento2} />
              </Tarjeta>
            )}
            <Tarjeta titulo="Escenas guardadas" derecha={<Text style={e.valor}>mantené para borrar</Text>}>
              <ScrollView horizontal showsHorizontalScrollIndicator={false} contentContainerStyle={{ paddingVertical: 6, gap: 8 }}>
                {ajustes.escenas.map((sc, i) => (
                  <TouchableOpacity key={i} style={e.escena} onPress={() => { tocar(); aplicarEscena(sc); }} onLongPress={() => borrarEscena(i)}>
                    <View style={[e.escenaColor, { backgroundColor: rgb(sc.r, sc.g, sc.b) }]} />
                    <Text style={e.escenaTxt} numberOfLines={1}>{sc.nombre}</Text>
                  </TouchableOpacity>
                ))}
                <TouchableOpacity style={[e.escena, e.escenaNueva]} onPress={guardarEscena}><Text style={[e.escenaTxt, { color: C.acento }]}>＋ Guardar esta</Text></TouchableOpacity>
              </ScrollView>
            </Tarjeta>
          </>)}

          {vista === ESC.FIESTA && (<>
            <Tarjeta titulo="Fiesta de cada noche" derecha={tele?.es === ESC.FIESTA && FIESTAS[tele.fi] ? <Text style={e.valor}>{(tele.it ?? 0) + 1}/{FIESTAS[tele.fi][2].length}</Text> : undefined}>
              <Text style={e.ayuda}>Una secuencia de animaciones y textos con la paleta de cada noche.</Text>
              <Opciones lista={(soporta18 ? [...FIESTAS, ['Mi fiesta', '✏️']] : FIESTAS).map(([n, ic], i) => [proyectoDe(i) ? `${n} (tuya)` : n, ic])}
                elegido={esc === 7 ? Object.keys(fiestasEditadas).map(Number).find((k) => fiestasEditadas[k] === ajustes.proyectoId) : config.fi}
                onElegir={elegirFiesta} />
              {soportaEditor && (() => {
                const f = fiestaVista != null ? fiestaVista : (esc === 7 ? Object.keys(fiestasEditadas).map(Number).find((k) => fiestasEditadas[k] === ajustes.proyectoId) : config.fi);
                if (f == null || f >= 8 || !FIESTAS[f]) return null;
                return (
                  <View style={[e.chipsWrap, { marginTop: 12 }]}>
                    <TouchableOpacity style={[e.chipW, { borderColor: C.acento }]} onPress={() => editarFiesta(f)}>
                      <Text style={[e.chipTxt, { color: C.texto }]}>✏️ Editar {FIESTAS[f][0]}</Text>
                    </TouchableOpacity>
                    {proyectoDe(f) && (
                      <TouchableOpacity style={e.chipW} onPress={() => volverAOriginal(f)}>
                        <Text style={e.chipTxt}>↺ Volver a la original</Text>
                      </TouchableOpacity>
                    )}
                  </View>
                );
              })()}
            </Tarjeta>
            {config.fi === 8 && soporta18 && (
              <Tarjeta titulo="✏️ Mi fiesta" derecha={<Text style={e.valor}>{miFiesta.length}/16</Text>}>
                <MiFiesta C={C} items={miFiesta} onCambiar={(n) => cambiarAjustes({ miFiesta: n })} onMostrar={mostrarMiFiesta} />
              </Tarjeta>
            )}
          </>)}

          {vista === ESC.MENSAJE && (<>
            <Tarjeta titulo="Mensaje">
              <View style={e.filaTexto}>
                <TextInput style={e.entrada} value={texto} onChangeText={setTexto} placeholder={(config.txt || 'Escribí algo').replace(/\^/g, 'Ñ').replace(/\*/g, '❤')}
                  placeholderTextColor={C.suave} maxLength={40} autoCapitalize="characters" returnKeyType="send" onSubmitEditing={mostrarTexto} />
                <TouchableOpacity style={e.botonIr} onPress={mostrarTexto}><Text style={e.botonIrTxt}>Mostrar</Text></TouchableOpacity>
              </View>
              {soporta18 && (
                <View style={e.chipsWrap}>
                  {MODOS_TEXTO.map(([id, n]) => <ChipW key={id} texto={n} activo={(config.tm || 0) === id} onPress={() => cambiar({ tm: id })} />)}
                  <ChipW texto="💾 Guardar" activo={false} onPress={guardarMensaje} />
                </View>
              )}
              {soporta18 && mensajes.length > 0 && (<>
                <Text style={e.subtitulo}>Mis mensajes</Text>
                <View style={e.chipsWrap}>
                  {mensajes.map((q) => (
                    <TouchableOpacity key={q} onLongPress={() => borrarMensaje(q)} onPress={() => { tocar(); setTexto(''); cambiar({ esc: ESC.MENSAJE, txt: q }); }} style={[e.chipW, q === config.txt && e.chipActivo]}>
                      <Text style={[e.chipTxt, q === config.txt && { color: C.texto }]}>{q.replace(/\^/g, 'Ñ').replace(/\*/g, '❤')}</Text>
                    </TouchableOpacity>
                  ))}
                </View>
              </>)}
              <Text style={e.subtitulo}>Rápidos</Text>
              <View style={e.chipsWrap}>
                {RAPIDOS.map((q) => <ChipW key={q} texto={q} activo={normalizarTexto(q) === config.txt} onPress={() => { setTexto(''); cambiar({ esc: ESC.MENSAJE, txt: normalizarTexto(q) }); }} />)}
              </View>
            </Tarjeta>
            <Tarjeta titulo="Estilo del texto">
              <Text style={e.subtituloPrimero}>Color</Text>
              <View style={e.chipsWrap}>{COLORES_TEXTO.map(([id, n]) => <ChipW key={id} texto={n} activo={config.tc === id} onPress={() => cambiar({ tc: id })} />)}</View>
              {config.tc === 3 && <PaletaColor />}
              <Text style={e.subtitulo}>Fondo</Text>
              <View style={e.chipsWrap}>{FONDOS.map(([id, n]) => <ChipW key={id} texto={n} activo={config.tf === id} onPress={() => cambiar({ tf: id })} />)}</View>
            </Tarjeta>
          </>)}

          {vista === ESC.ANIM && (
            <Tarjeta titulo="Animaciones" derecha={config.rot ? <Text style={[e.valor, { color: C.acento2 }]}>cada {formatoTiempo(config.rot)}</Text> : undefined}>
              {soporta18 && <Rotacion C={C} valor={config.rot || 0} onCambio={(sg) => cambiar({ rot: sg, esc: ESC.ANIM })} />}
              {soporta18 && <Text style={[e.subtitulo, { marginBottom: -2 }]}>Elegí desde cuál arranca</Text>}
              <Opciones lista={soporta18 ? ANIMS : ANIMS.slice(0, PRIMERA_MUSICAL)} elegido={config.an} onElegir={(i) => cambiar({ an: i, esc: ESC.ANIM })} />
              {soporta18 && <Text style={e.ayuda}>Las últimas 4 siguen la música con el micrófono.</Text>}
            </Tarjeta>
          )}

          {vista === ESC.JUEGO && (
            <Tarjeta titulo={`${JUEGOS[config.jg]?.[1] || '🎮'} ${JUEGOS[config.jg]?.[0] || 'Juegos'}`} derecha={tele?.es === ESC.JUEGO ? <Text style={e.valor}>récord {tele.rec ?? 0}</Text> : undefined}>
              <Text style={e.estadoJuego}>
                {tele?.es === ESC.JUEGO ? (tele.gs === 2 ? `${tele.pts ?? 0} puntos` : tele.gs === 3 ? `${tele.pts ?? 0} puntos · ${ESTADO_JUEGO[3]}` : ESTADO_JUEGO[tele.gs ?? 0]) : ' '}
              </Text>
              <Gamepad />
              <Text style={[e.ayuda, { textAlign: 'center', marginTop: 12 }]}>{JUEGOS[config.jg]?.[2]}</Text>
              <Opciones lista={JUEGOS} elegido={config.jg} onElegir={(i) => cambiar({ jg: i, esc: ESC.JUEGO })} />
            </Tarjeta>
          )}

          {vista === ESC.DIBUJO && (
            <Tarjeta titulo="Dibujo" derecha={<Text style={e.valor}>se ve al instante</Text>}>
              <Lienzo C={C} guardados={ajustes.dibujos || []} onGuardados={(d) => cambiarAjustes({ dibujos: d })}
                inicial={ajustes.lienzo} onCambio={(h) => { lienzoPend.current = h; guardarLienzo(); }} />
            </Tarjeta>
          )}

          {vista === ESC.RELOJ && soporta111 && <Tarjeta titulo="🎆 Año Nuevo"><AnioNuevo C={C} ajustes={ajustes} cambiarAjustes={cambiarAjustes} teleRef={teleRef} conectada={conectada} /></Tarjeta>}
          {vista === ESC.RELOJ && <Tarjeta titulo="Reloj y cuenta regresiva"><Reloj C={C} config={config} cambiar={cambiar} /></Tarjeta>}

          {(vista === ESC.FIESTA || vista === ESC.MENSAJE || vista === ESC.ANIM || vista === ESC.RELOJ || vista === ESC.DIBUJO) && (
            <Tarjeta titulo="Ajustes del efecto">
              <View style={e.filaEntre}>
                <View style={{ flex: 1 }}><Text style={e.etiqueta}>Sigue la música 🎤</Text><Text style={e.ayuda}>El brillo late con el ritmo del micrófono.</Text></View>
                <Interruptor valor={!!config.mus} onPress={() => cambiar({ mus: config.mus ? 0 : 1 })} />
              </View>
              {vista !== ESC.DIBUJO && (<>
                <Text style={e.subtitulo}>Paleta{vista === ESC.FIESTA ? ' (automática = la de la fiesta)' : ''}</Text>
                <View style={e.chipsWrap}>{PALETAS.map(([id, n]) => <ChipW key={id} texto={n} activo={(config.pal || 0) === id} onPress={() => cambiar({ pal: id })} />)}</View>
              </>)}
              {(vista === ESC.FIESTA || vista === ESC.MENSAJE || vista === ESC.ANIM) && (<>
                <View style={[e.filaEntre, { marginTop: 14 }]}><Text style={e.etiqueta}>Velocidad</Text><Text style={e.valor}>{config.vel}</Text></View>
                <Deslizador valor={config.vel} min={1} max={10} onCambio={(v) => cambiar({ vel: v })} colorRelleno={C.acento2} />
              </>)}
            </Tarjeta>
          )}

          {vista === 'inv' && (
            <Tarjeta titulo="🎮 Tus amigos juegan" derecha={soporta191 && tele?.gq > 0 ? <Text style={[e.valor, { color: C.verde }]}>{tele.gq} en la fila</Text> : undefined}>
              {soporta191 ? (<>
                <View style={e.filaEntre}>
                  <View style={{ flex: 1 }}><Text style={e.etiqueta}>Pueden jugar</Text><Text style={e.ayuda}>Escanean el QR y su celu se vuelve un joystick. Sin internet.</Text></View>
                  <Interruptor valor={config.inv === 1} onPress={() => cambiar({ inv: config.inv === 1 ? 0 : 1 })} />
                </View>
                {config.inv === 1 && (<>
                  {tele?.gj ? (
                    <View style={e.jugandoAhora}>
                      <Text style={e.etiqueta}>Juega {tele.gn || 'alguien'}{tele.gt ? ` · ${Math.floor(tele.gt / 60)}:${String(tele.gt % 60).padStart(2, '0')}` : ''}</Text>
                      <TouchableOpacity onPress={() => { tocar(); cambiar({ ps: 1 }); }} style={e.pasarTurno}><Text style={e.pasarTurnoTxt}>Pasar turno ⏭</Text></TouchableOpacity>
                    </View>
                  ) : null}
                  <View style={e.qrCaja}><Image source={require('./assets/qr_invitados.png')} style={e.qr} /></View>
                  <Text style={[e.subtitulo, { textAlign: 'center' }]}>Cada turno dura</Text>
                  <View style={[e.chipsWrap, { justifyContent: 'center' }]}>
                    {[[60, '1 min'], [120, '2 min'], [180, '3 min'], [300, '5 min']].map(([v, t]) => <ChipW key={v} texto={t} activo={config.tt === v} onPress={() => cambiar({ tt: v })} />)}
                  </View>
                  <View style={e.pasosInv}>
                    {['Escanean con la cámara', 'Tocan "Conectarse"', 'En iPhone se abre solo. En Android tocan el aviso "Iniciar sesión en la red"'].map((t, i) => (
                      <View key={i} style={e.pasoInv}><Text style={e.pasoInvN}>{i + 1}</Text><Text style={[e.ayuda, { flex: 1, marginTop: 0 }]}>{t}</Text></View>
                    ))}
                  </View>
                  <Text style={e.ayuda}>Si algo falla: en el navegador, 4.3.2.1. Si tocás algo en la app mientras juegan, vuelve lo tuyo y esperan 1 minuto.</Text>
                </>)}
              </>) : <Text style={e.ayuda}>Actualizá la placa (⚙️ arriba) para que tus amigos jueguen con el QR.</Text>}
            </Tarjeta>
          )}
        </View>
      </ScrollView>

      {ajustes.boliche && <View pointerEvents="none" style={e.boliche} />}

      {/* ---------- Ajustes ---------- */}
      <Modal visible={verAjustes} transparent animationType="slide" onRequestClose={() => setVerAjustes(false)}>
        <View style={e.veloAbajo}>
          <View style={e.hoja}>
            <View style={e.asa} />
            <View style={e.filaEntre}><Text style={e.hojaTitulo}>Ajustes</Text>
              <TouchableOpacity onPress={() => setVerAjustes(false)} style={e.cerrarX}><Text style={{ color: C.texto, fontSize: 18 }}>✕</Text></TouchableOpacity></View>
            <ScrollView showsVerticalScrollIndicator={false} style={{ marginTop: 8 }}>
              <View style={[!conectada && { opacity: 0.35 }]} pointerEvents={conectada ? 'auto' : 'none'}>
                <Tarjeta titulo="Micrófono" derecha={<Text style={e.valor}>sensibilidad {config.sens}</Text>}>
                  <Deslizador valor={config.sens} min={1} max={100} onCambio={(v) => cambiar({ sens: v })} colorRelleno={C.verde} />
                  <Text style={e.ayuda}>Boliche: 30 a 50 · casa: 70 a 100.</Text>
                  <TouchableOpacity style={e.botonSec} onPress={() => { tocar(); setVerAjustes(false); setVerMic(true); }}><Text style={e.botonSecTxt}>🎤 Ver qué escucha</Text></TouchableOpacity>
                  <TouchableOpacity style={[e.botonSec, { marginTop: 8 }]} onPress={() => {
                    tocar();
                    if (esMasNueva('1.10.3', version)) { Alert.alert('Actualizá la placa', 'La calibración necesita el firmware 1.10.3.'); return; }
                    setVerAjustes(false); setVerCal(true);
                  }}><Text style={e.botonSecTxt}>⚡ Calibrar corriente</Text></TouchableOpacity>
                </Tarjeta>
                <Tarjeta titulo="Apagar en" derecha={config.tmr ? <Text style={[e.valor, { color: C.amarillo }]}>faltan {config.tmr} min</Text> : undefined}>
                  <View style={e.chipsWrap}>{TIMERS.map(([m, t]) => <ChipW key={m} texto={t} activo={m === 0 ? !config.tmr : false} onPress={() => cambiar({ tmr: m })} />)}</View>
                </Tarjeta>
                <Tarjeta titulo="Límite de corriente" derecha={tele && typeof tele.ma === 'number' && tele.ma > 0 ? <Text style={[e.valor, tele.lim ? { color: C.amarillo } : null]}>{tele.lim ? '⚠️ limitando · ' : 'ahora '}{(tele.ma / 1000).toFixed(2).replace('.', ',')} A</Text> : undefined}>
                  <View style={e.chipsWrap}>
                    {[[0, 'Sin límite'], [1000, '1 A'], [1500, '1,5 A'], [1800, '1,8 A'], [2000, '2 A'], [2200, '2,2 A']].map(([v, t]) => (
                      <ChipW key={v} texto={t} activo={(config.lmt ?? 2000) === v} onPress={() => cambiar({ lmt: v })} />
                    ))}
                  </View>
                  <Text style={e.ayuda}>Si algo consumiría más, la matriz baja el brillo sola justo lo necesario. Calculado con tus medidas (incluye que a mucha corriente consume menos por la caída de tensión). Con este cableado la matriz no pasa de ≈ 2,4 A.</Text>
                </Tarjeta>
                <Tarjeta titulo="Antena de la placa">
                  <View style={e.chipsWrap}>
                    <ChipW texto="Interna" activo={!config.ant} onPress={() => cambiar({ ant: 0 })} />
                    <ChipW texto="Externa (U.FL)" activo={!!config.ant} onPress={() => cambiar({ ant: 1 })} />
                  </View>
                  <Text style={e.ayuda}>"Externa" solo si conectaste una antena a la XIAO.</Text>
                </Tarjeta>
              </View>
              <Tarjeta titulo="Actualizaciones">
                <View style={e.filaEntre}><Text style={e.etiqueta}>Placa</Text><Text style={e.valor}>v{version}</Text></View>
                <TouchableOpacity onLongPress={forzarApp} delayLongPress={1500}>
                  <View style={[e.filaEntre, { marginTop: 6 }]}><Text style={e.etiqueta}>App</Text><Text style={e.valor}>v{VERSION_APP}</Text></View>
                </TouchableOpacity>
                <TouchableOpacity style={e.boton} onPress={() => { setVerAjustes(false); buscarActualizaciones(); }}><Text style={e.botonTxt}>Buscar actualizaciones</Text></TouchableOpacity>
              </Tarjeta>
            </ScrollView>
          </View>
        </View>
      </Modal>

      {verEditor && <Editor C={C} visible={verEditor} onCerrar={() => setVerEditor(false)} proyectos={ajustes.proyectos || []} proyectoId={ajustes.proyectoId}
        onGuardar={guardarProyecto} conectado={conectada} teleRef={teleRef} prendida={prendida} />}
      {verCal && <Calibracion visible={verCal} onCerrar={() => setVerCal(false)} medidas={ajustes.medidasCorriente || {}} onMedidas={(m) => cambiarAjustes({ medidasCorriente: m })} />}
      <DiagMic visible={verMic} onCerrar={() => { setVerMic(false); setMic(null); }} mic={mic} conectada={conectada} />

      {/* Ventana de actualizaciones */}
      <Modal visible={!!act} transparent animationType="fade" onRequestClose={() => act?.fase !== 'pasando' && setAct(null)}>
        <View style={e.velo}>
          <View style={e.ventana}>
            <Text style={e.hojaTitulo}>Actualizaciones</Text>
            {act?.fase === 'buscando' && <ActivityIndicator color={C.acento} style={{ marginVertical: 16 }} />}
            {act?.fase === 'lista' && (
              <>
                {!!act.errores && <Text style={[e.mensaje, { color: C.amarillo }]}>No pude revisar GitHub ({act.errores}). Probá con datos móviles o en un rato.</Text>}
                {!act.fw && !act.app && !act.errores && conectada && <Text style={e.mensaje}>Está todo al día: firmware v{version} y app v{VERSION_APP}.</Text>}
                {!act.fw && !act.app && !act.errores && !conectada && <Text style={e.mensaje}>La app está al día (v{VERSION_APP}).{act.fwRemota ? ` El último firmware es v${act.fwRemota.version}.` : ''}</Text>}
                {act.fw && (
                  <View style={e.bloqueAct}>
                    <Text style={e.etiqueta}>Firmware v{act.fw.version} (tenés v{version})</Text>
                    {!!act.fw.notas && <Text style={e.notas}>{act.fw.notas}</Text>}
                    <TouchableOpacity style={e.boton} onPress={() => instalarFirmware(act.fw)}><Text style={e.botonTxt}>Instalar en la placa</Text></TouchableOpacity>
                  </View>
                )}
                {act.app && (
                  <View style={e.bloqueAct}>
                    <Text style={e.etiqueta}>App v{act.app.version} (tenés v{VERSION_APP})</Text>
                    {!!act.app.notas && <Text style={e.notas}>{act.app.notas}</Text>}
                    <TouchableOpacity style={e.boton} onPress={() => instalarApp(act.app)}><Text style={e.botonTxt}>Descargar e instalar</Text></TouchableOpacity>
                  </View>
                )}
                {!conectada && act.fwRemota && <Text style={[e.ayuda, { color: C.amarillo }]}>⚠️ La matriz no está conectada: prendela y esperá a que diga «Conectada» para poder actualizarla.</Text>}
              </>
            )}
            {(act?.fase === 'pasando' || act?.fase === 'mensaje') && <Text style={e.mensaje}>{act.mensaje}</Text>}
            {act?.fase === 'pasando' && typeof act.progreso === 'number' && (
              <>
                {!!act.paso && <Text style={e.valor}>Paso {act.paso}</Text>}
                <View style={e.barra}><View style={[e.barraRelleno, { width: `${act.progreso}%` }]} /></View>
                <View style={e.filaEntre}>
                  <Text style={e.valor}>{act.detalle || ''}</Text>
                  <Text style={[e.valor, { color: C.texto, fontWeight: '800' }]}>{act.progreso}%</Text>
                </View>
              </>
            )}
            {act?.fase === 'pasando' && act.cancelable && (
              <TouchableOpacity style={e.botonSec} onPress={async () => { await cancelarDescargaApp(); setAct(null); }}><Text style={e.botonSecTxt}>Cancelar</Text></TouchableOpacity>
            )}
            {act?.fase !== 'pasando' && act?.fase !== 'buscando' && (
              <TouchableOpacity style={e.botonSec} onPress={() => setAct(null)}><Text style={e.botonSecTxt}>Cerrar</Text></TouchableOpacity>
            )}
          </View>
        </View>
      </Modal>
    </View>
  );
}

const e = StyleSheet.create({
  pantalla: { flex: 1, backgroundColor: C.fondo },
  brilloFondo: { position: 'absolute', top: -160, left: -60, right: -60, height: 420, borderRadius: 400, backgroundColor: 'rgba(42,15,58,0.55)' },
  contenido: { padding: 16, paddingTop: (RNStatusBar.currentHeight || 24) + 10, paddingBottom: 60 },
  encabezado: { flexDirection: 'row', alignItems: 'center', marginBottom: 14, gap: 8 },
  marca: { color: C.texto, fontSize: 22, fontWeight: '900', letterSpacing: 1.5 },
  pildora: { flexDirection: 'row', alignItems: 'center', alignSelf: 'flex-start', marginTop: 6, paddingHorizontal: 10, paddingVertical: 4, borderRadius: 20, backgroundColor: C.sup, borderWidth: 1, borderColor: C.borde },
  punto: { width: 8, height: 8, borderRadius: 4, marginRight: 6, elevation: 4 },
  estado: { color: C.suave, fontSize: 13, fontWeight: '600' },
  iconoBtn: { width: 44, height: 44, borderRadius: 22, borderWidth: 1, borderColor: C.borde, backgroundColor: C.sup, alignItems: 'center', justifyContent: 'center' },
  iconoTxt: { fontSize: 18 },
  power: { width: 56, height: 56, borderRadius: 28, borderWidth: 1, borderColor: C.borde, alignItems: 'center', justifyContent: 'center', backgroundColor: C.sup },
  hero: { backgroundColor: C.sup, borderRadius: 26, padding: 14, borderWidth: 1, borderColor: C.borde, marginBottom: 14 },
  heroFila: { flexDirection: 'row', gap: 14 },
  marco: { padding: 8, borderRadius: 18, backgroundColor: '#000', borderWidth: 1, borderColor: '#1E1E30' },
  heroInfo: { flex: 1, justifyContent: 'center' },
  heroEtq: { color: C.acento2, fontSize: 11, fontWeight: '800', letterSpacing: 1.5 },
  heroNombre: { color: C.texto, fontSize: 22, fontWeight: '800', marginTop: 6, lineHeight: 27 },
  heroSub: { color: C.suave, fontSize: 13, marginTop: 6, fontWeight: '600' },
  pasos: { flexDirection: 'row', gap: 8, marginTop: 14 },
  pasoBtn: { flex: 1, height: 44, borderRadius: 14, backgroundColor: C.sup2, borderWidth: 1, borderColor: C.borde, alignItems: 'center', justifyContent: 'center' },
  pasoTxt: { color: C.texto, fontSize: 18 },
  filaBrillo: { flexDirection: 'row', alignItems: 'center', gap: 10, marginTop: 10 },
  sol: { fontSize: 18 },
  brilloNum: { color: C.texto, fontWeight: '800', fontSize: 15, width: 44, textAlign: 'right', fontVariant: ['tabular-nums'] },
  secciones: { flexDirection: 'row', flexWrap: 'wrap', gap: 8, marginBottom: 14 },
  sinConexion: { flexDirection: 'row', alignItems: 'center', gap: 8, backgroundColor: '#2A2410', borderRadius: 14, paddingHorizontal: 10, paddingVertical: 8, marginBottom: 10 },
  sinConexionTxt: { flex: 1, color: '#FDE68A', fontSize: 12, fontWeight: '600' },
  sinConexionBtn: { backgroundColor: '#3A3216', borderRadius: 10, paddingHorizontal: 10, paddingVertical: 6 },
  editorBtn: { flexDirection: 'row', alignItems: 'center', backgroundColor: '#160A1C', borderRadius: 22, borderWidth: 1, borderColor: '#3A1838', padding: 14, marginBottom: 10 },
  editorTit: { color: C.texto, fontSize: 18, fontWeight: '900' },
  editorSub: { color: C.suave, fontSize: 13, marginTop: 2 },
  seccion: { width: '23.2%', aspectRatio: 1, borderRadius: 20, backgroundColor: C.sup, borderWidth: 1, borderColor: C.borde, alignItems: 'center', justifyContent: 'center' },
  seccionActiva: { backgroundColor: '#2A0F22', borderColor: C.acento },
  seccionIco: { fontSize: 26 },
  seccionTxt: { color: C.suave, fontSize: 12, fontWeight: '700', marginTop: 6 },
  seccionPunto: { position: 'absolute', top: 8, right: 8, width: 7, height: 7, borderRadius: 4, backgroundColor: C.acento2 },
  tarjeta: { backgroundColor: C.sup, borderRadius: 24, padding: 16, marginBottom: 12, borderWidth: 1, borderColor: C.borde },
  filaTitulo: { flexDirection: 'row', justifyContent: 'space-between', alignItems: 'center', marginBottom: 6 },
  tituloTarjeta: { color: C.texto, fontSize: 18, fontWeight: '800' },
  valor: { color: C.suave, fontSize: 13, fontVariant: ['tabular-nums'], fontWeight: '600' },
  ayuda: { color: C.suave, fontSize: 13, marginTop: 6, lineHeight: 18 },
  etiqueta: { color: C.texto, fontSize: 15, fontWeight: '700' },
  filaEntre: { flexDirection: 'row', justifyContent: 'space-between', alignItems: 'center', gap: 12 },
  grilla: { flexDirection: 'row', flexWrap: 'wrap', justifyContent: 'space-between', marginTop: 10, rowGap: 8 },
  opcion: { width: '31.8%', height: 84, borderRadius: 18, backgroundColor: C.sup2, borderWidth: 1, borderColor: C.borde, alignItems: 'center', justifyContent: 'center' },
  opcionElegida: { borderColor: C.acento, backgroundColor: '#2A0F22' },
  opcionViendo: { borderColor: C.acento2, borderStyle: 'dashed' },
  opcionIco: { fontSize: 26 },
  opcionTxt: { color: C.suave, fontSize: 12, marginTop: 5, fontWeight: '700' },
  mic: { position: 'absolute', top: 5, right: 7, fontSize: 11 },
  muestra: { width: 26, height: 26, borderRadius: 13, borderWidth: 2, borderColor: C.borde },
  presets: { flexDirection: 'row', justifyContent: 'space-between', marginVertical: 10 },
  preset: { width: 30, height: 30, borderRadius: 15 },
  presetActivo: { borderWidth: 3, borderColor: '#fff' },
  chipsWrap: { flexDirection: 'row', flexWrap: 'wrap', marginTop: 8, gap: 7 },
  chipW: { paddingHorizontal: 13, paddingVertical: 9, borderRadius: 20, backgroundColor: C.sup2, borderWidth: 1, borderColor: C.borde },
  chip: { flex: 1, flexDirection: 'row', alignItems: 'center', justifyContent: 'center', paddingVertical: 10, borderRadius: 20, backgroundColor: C.sup2, borderWidth: 1, borderColor: C.borde },
  chipActivo: { borderColor: C.acento, backgroundColor: '#2A0F22' },
  chipTxt: { color: C.suave, fontWeight: '700', fontSize: 13 },
  chipColor: { width: 12, height: 12, borderRadius: 6, marginRight: 6 },
  switch: { width: 52, height: 30, borderRadius: 15, backgroundColor: C.borde, padding: 3, justifyContent: 'center' },
  switchBola: { width: 24, height: 24, borderRadius: 12, backgroundColor: '#fff' },
  escena: { flexDirection: 'row', alignItems: 'center', paddingHorizontal: 12, height: 40, borderRadius: 20, backgroundColor: C.sup2, borderWidth: 1, borderColor: C.borde, maxWidth: 170 },
  escenaNueva: { borderStyle: 'dashed', borderColor: C.acento, backgroundColor: 'transparent' },
  escenaColor: { width: 16, height: 16, borderRadius: 8, marginRight: 8 },
  escenaTxt: { color: C.texto, fontWeight: '700', fontSize: 13 },
  subtitulo: { color: C.suave, fontSize: 12, marginTop: 16, fontWeight: '800', letterSpacing: .8, textTransform: 'uppercase' },
  subtituloPrimero: { color: C.suave, fontSize: 12, marginTop: 4, fontWeight: '800', letterSpacing: .8, textTransform: 'uppercase' },
  filaTexto: { flexDirection: 'row', gap: 8, marginTop: 6 },
  entrada: { flex: 1, color: C.texto, backgroundColor: '#0B0B14', borderWidth: 1, borderColor: C.borde, borderRadius: 14, paddingHorizontal: 14, fontSize: 17, fontWeight: '700', height: 50 },
  botonIr: { backgroundColor: C.acento, borderRadius: 14, paddingHorizontal: 18, justifyContent: 'center' },
  botonIrTxt: { color: '#fff', fontWeight: '800', fontSize: 15 },
  estadoJuego: { color: C.acento2, fontSize: 15, fontWeight: '800', textAlign: 'center', marginTop: 2 },
  jugandoAhora: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', marginTop: 12, padding: 12, borderRadius: 16, backgroundColor: '#0F2A1A', borderWidth: 1, borderColor: '#1F5133' },
  pasarTurno: { paddingHorizontal: 12, paddingVertical: 8, borderRadius: 12, backgroundColor: C.sup2 },
  pasarTurnoTxt: { color: C.acento, fontWeight: '800' },
  qrCaja: { alignSelf: 'center', backgroundColor: '#fff', padding: 12, borderRadius: 22, marginTop: 14 },
  qr: { width: 220, height: 220 },
  pasosInv: { marginTop: 14, gap: 8 },
  pasoInv: { flexDirection: 'row', alignItems: 'center', gap: 10 },
  pasoInvN: { width: 24, height: 24, borderRadius: 12, backgroundColor: C.acento, color: '#fff', textAlign: 'center', fontWeight: '900', lineHeight: 24, overflow: 'hidden' },
  boliche: { position: 'absolute', top: 0, left: 0, right: 0, bottom: 0, backgroundColor: 'rgba(0,0,0,0.55)' },
  boton: { backgroundColor: C.acento, borderRadius: 16, paddingVertical: 15, alignItems: 'center', marginTop: 12 },
  botonTxt: { color: '#fff', fontWeight: '800', fontSize: 16 },
  botonSec: { backgroundColor: C.sup2, borderColor: C.borde, borderWidth: 1, borderRadius: 16, paddingVertical: 13, alignItems: 'center', marginTop: 10 },
  botonSecTxt: { color: C.texto, fontWeight: '700' },
  veloAbajo: { flex: 1, backgroundColor: 'rgba(0,0,0,0.6)', justifyContent: 'flex-end' },
  hoja: { maxHeight: '88%', backgroundColor: C.fondo, borderTopLeftRadius: 28, borderTopRightRadius: 28, padding: 16, paddingBottom: 30, borderWidth: 1, borderColor: C.borde },
  asa: { alignSelf: 'center', width: 44, height: 5, borderRadius: 3, backgroundColor: C.borde, marginBottom: 10 },
  hojaTitulo: { color: C.texto, fontSize: 22, fontWeight: '900' },
  cerrarX: { width: 38, height: 38, borderRadius: 19, backgroundColor: C.sup, alignItems: 'center', justifyContent: 'center' },
  velo: { flex: 1, backgroundColor: 'rgba(0,0,0,0.65)', justifyContent: 'center', padding: 22 },
  ventana: { backgroundColor: C.sup, borderRadius: 26, padding: 20, borderWidth: 1, borderColor: C.borde },
  bloqueAct: { marginTop: 12, paddingTop: 12, borderTopWidth: 1, borderTopColor: C.borde },
  notas: { color: C.suave, fontSize: 14, marginTop: 6, lineHeight: 20 },
  mensaje: { color: C.suave, fontSize: 15, marginVertical: 12, lineHeight: 21 },
  barra: { height: 12, borderRadius: 6, marginTop: 8, backgroundColor: C.borde, overflow: 'hidden', marginBottom: 6 },
  barraRelleno: { height: '100%', backgroundColor: C.acento },
});
