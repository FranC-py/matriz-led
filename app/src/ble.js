// Conexión Bluetooth con la XIAO de la matriz (mismo esquema que VitaLink)
import { BleManager, State } from 'react-native-ble-plx';
import { PermissionsAndroid, Platform, AppState } from 'react-native';
import { decode as decodeBase64, encode as encodeBase64 } from 'base-64';

import { anotarConfig, anotarDibujo, anotarProyecto, anotarBoton, espejo } from './espejo';

export const SERVICIO = '6e5a0001-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_CONFIG = '6e5a0002-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_MODOS = '6e5a0003-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_OTA_VERSION = '6e5a0004-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_OTA_CONTROL = '6e5a0005-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_OTA_DATOS = '6e5a0006-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_TELEMETRIA = '6e5a0007-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_MIC = '6e5a0008-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_BOTON = '6e5a0009-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_DIBUJO = '6e5a000a-3c1f-4b8e-9d2a-7a1c0f4b2e10';
const CAR_PANTALLA = '6e5a000b-3c1f-4b8e-9d2a-7a1c0f4b2e10';

// La vista en vivo va directo al componente que la dibuja (sin redibujar toda la app)
const oyentesPantalla = new Set();
export const escucharPantalla = (fn) => { oyentesPantalla.add(fn); return () => oyentesPantalla.delete(fn); };

// Hora local en segundos (la matriz no tiene reloj propio)
export const horaLocal = () => Math.floor(Date.now() / 1000) - new Date().getTimezoneOffset() * 60;
const aBytes = (txt) => { const b = new Uint8Array(txt.length); for (let i = 0; i < txt.length; i++) b[i] = txt.charCodeAt(i) & 255; return b; };
const aBase64 = (bytes) => { let s = ''; for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i]); return encodeBase64(s); };

const manager = new BleManager();
let dispositivo = null;
let subs = [];
let alCambiar = () => {};          // callback de la pantalla
let usuarioDesconecto = false;
let actualizando = false;
let buscando = false;        // hay un escaneo en curso
let conectando = false;      // hay una conexión en curso
let ultimoId = null;         // última matriz conectada (para reconectar directo, sin escanear)
let reintento = null;        // próximo intento programado
let vigilante = null;        // revisa cada tanto que esté conectada
let btPrendido = true;
let iniciando = false;      // pidiendo permisos

const leerTexto = async (car) => {
  const c = await dispositivo.readCharacteristicForService(SERVICIO, car);
  return c?.value ? decodeBase64(c.value) : '';
};

// "on=1;bri=80;modo=2;txt=HOLA" -> { on: 1, bri: 80, modo: 2, txt: 'HOLA' }
export const parsearConfig = (txt) => {
  const o = {};
  txt.split(';').forEach((par) => {
    const i = par.indexOf('=');
    if (i <= 0) return;
    const k = par.slice(0, i).trim(), v = par.slice(i + 1);
    o[k] = k === 'txt' || k === 'ctx' ? v : parseInt(v, 10);
  });
  return o;
};

// "Color|c;Arcoiris|v" -> [{ nombre, usaColor, usaVel, usaMic }]
const parsearModos = (txt) =>
  txt.split(';').filter(Boolean).map((m, i) => {
    const [nombre, usa = ''] = m.split('|');
    return { id: i, nombre, usaColor: usa.includes('c'), usaVel: usa.includes('v'), usaMic: usa.includes('m') };
  });

export const pedirPermisos = async () => {
  if (Platform.OS !== 'android') return;
  await PermissionsAndroid.requestMultiple([
    PermissionsAndroid.PERMISSIONS.ACCESS_FINE_LOCATION,
    PermissionsAndroid.PERMISSIONS.BLUETOOTH_SCAN,
    PermissionsAndroid.PERMISSIONS.BLUETOOTH_CONNECT,
  ]);
};

const limpiarSubs = () => {
  subs.forEach((s) => { try { s.remove(); } catch (e) {} });
  subs = [];
};

export const escuchar = (fn) => { alCambiar = fn; };

const programarReintento = (ms) => {
  if (usuarioDesconecto) return;
  clearTimeout(reintento);
  reintento = setTimeout(() => { reintento = null; buscarYConectar(true); }, ms);
};

// Vigilante: cada 8 s, si no está conectada ni buscando, vuelve a intentar. Nunca se rinde.
const arrancarVigilante = () => {
  if (vigilante) return;
  vigilante = setInterval(() => {
    if (!dispositivo && !buscando && !conectando && !reintento && !usuarioDesconecto && btPrendido) buscarYConectar(true);
  }, 8000);
};

// Busca la matriz y se conecta sola (y sigue intentando hasta lograrlo)
export const buscarYConectar = async (automatico = false) => {
  if (!automatico) usuarioDesconecto = false;
  arrancarVigilante();
  if (dispositivo || buscando || conectando || iniciando) return;
  iniciando = true;
  try { await pedirPermisos(); } catch (e) {} finally { iniciando = false; }
  if (dispositivo || buscando || conectando) return;
  if (!btPrendido) { alCambiar({ estado: 'sin_bluetooth' }); return; }

  // 1) Directo a la última matriz conocida (más rápido que escanear)
  if (ultimoId) {
    const ok = await conectar(ultimoId, true);
    if (ok || dispositivo) return;
  }

  // 2) Escaneo
  buscando = true;
  alCambiar({ estado: 'buscando' });
  try { manager.stopDeviceScan(); } catch (e) {}
  const timeout = setTimeout(() => {
    try { manager.stopDeviceScan(); } catch (e) {}
    buscando = false;
    if (!dispositivo) {
      alCambiar({ estado: 'no_encontrada' });
      programarReintento(2500);   // sigue buscando
    }
  }, 12000);

  let encontrada = false;
  manager.startDeviceScan([SERVICIO], null, (error, d) => {
    if (encontrada) return;
    if (error) {
      clearTimeout(timeout);
      buscando = false;
      alCambiar({ estado: 'error', mensaje: error.message });
      programarReintento(3000);
      return;
    }
    if (!d) return;
    encontrada = true;
    clearTimeout(timeout);
    try { manager.stopDeviceScan(); } catch (e) {}
    buscando = false;
    conectar(d.id, false);
  });
};

const conectar = async (id, directo) => {
  if (dispositivo || conectando) return false;
  conectando = true;
  alCambiar({ estado: 'conectando' });
  try {
    dispositivo = await manager.connectToDevice(id, { refreshGatt: 'OnConnected', timeout: directo ? 6000 : 12000 });
    ultimoId = id;
    await dispositivo.discoverAllServicesAndCharacteristics();
    try { dispositivo = await dispositivo.requestMTU(517); } catch (e) {}

    // De a una: Android no deja hacer dos lecturas a la vez
    const config = await leerTexto(CAR_CONFIG);
    const modos = await leerTexto(CAR_MODOS);
    const version = await leerTexto(CAR_OTA_VERSION);

    limpiarSubs();
    subs.push(dispositivo.onDisconnected(() => {
      dispositivo = null;
      limpiarSubs();
      alCambiar({ estado: 'desconectada' });
      // Reconexión automática (salvo que el usuario la haya cortado); después de una OTA espera que reinicie
      programarReintento(actualizando ? 4000 : 800);
    }));
    subs.push(dispositivo.monitorCharacteristicForService(SERVICIO, CAR_CONFIG, (err, c) => {
      if (!err && c?.value) { const cf = parsearConfig(decodeBase64(c.value)); anotarConfig(cf, true); alCambiar({ config: cf }); }
    }));
    // Telemetría (firmware 1.1+): consumo, modo que se ve y colores para la vista previa
    subs.push(dispositivo.monitorCharacteristicForService(SERVICIO, CAR_TELEMETRIA, (err, c) => {
      if (err || !c?.value) return;
      const t = {};
      decodeBase64(c.value).split(';').forEach((par) => {
        const [k, v] = par.split('=');
        if (k === 'p') t.colores = (v || '').split(',').filter(Boolean).map((h) => `#${h}`);
        else if (k === 'gn') t.gn = v || '';
        else if (k) t[k] = parseInt(v, 10);
      });
      alCambiar({ tele: t });
    }));
    // Diagnóstico del micrófono (firmware 1.3+)
    subs.push(dispositivo.monitorCharacteristicForService(SERVICIO, CAR_MIC, (err, c) => {
      if (err || !c?.value) return;
      const m = {};
      decodeBase64(c.value).split(';').forEach((par) => {
        const [k, v] = par.split('=');
        if (k === 'b') m.bandas = (v || '').split(',').map((n) => parseInt(n, 10) || 0);
        else if (k === 'ch') m.ch = v;
        else if (k) m[k] = parseInt(v, 10);
      });
      alCambiar({ mic: m });
    }));

    conectando = false;
    // Vista en vivo de la matriz (firmware 1.8+)
    subs.push(dispositivo.monitorCharacteristicForService(SERVICIO, CAR_PANTALLA, (err, c) => {
      if (err || !c?.value) return;
      const b = aBytes(decodeBase64(c.value));
      oyentesPantalla.forEach((fn) => fn(b));
    }));

    alCambiar({
      estado: 'conectada',
      config: parsearConfig(config),
      modos: parsearModos(modos),
      version: version.trim(),
    });
    anotarConfig(parsearConfig(config), true);
    enviarConfig({ hora: horaLocal() });   // para el reloj y la cuenta regresiva (y manda lo cambiado sin conexión)
    // Lo que se armó sin conexión: el dibujo y el proyecto del editor
    if (espejo.dibujoPendiente) {
      espejo.dibujoPendiente = false;
      [...espejo.dibujo].forEach((b) => mandarDibujo(b));
    }
    if (espejo.proyectoPendiente && espejo.proyecto) {
      espejo.proyectoPendiente = false;
      mandarPaquetesProyecto(espejo.proyecto);
    }
    return true;
  } catch (e) {
    const d = dispositivo;
    dispositivo = null;
    conectando = false;
    limpiarSubs();
    if (d) { try { await d.cancelConnection(); } catch (e2) {} }
    if (directo) return false;          // falló el intento directo: sigue con el escaneo
    alCambiar({ estado: 'error', mensaje: e.message });
    programarReintento(2000);
    return false;
  }
};

export const desconectar = async () => {
  usuarioDesconecto = true;
  clearTimeout(reintento); reintento = null;
  try { manager.stopDeviceScan(); } catch (e) {}
  if (dispositivo) { try { await dispositivo.cancelConnection(); } catch (e) {} }
};

// ---- Envío de cambios: se juntan y se manda solo el último (para los deslizadores) ----
let pendiente = {};
let enviando = false;

export const enviarConfig = async (cambios) => {
  anotarConfig(cambios);   // el simulador lo ve aunque no haya conexión
  pendiente = { ...pendiente, ...cambios };   // sin conexión queda guardado y se manda al conectar
  if (!dispositivo) delete pendiente.nyp;   // una prueba de Año Nuevo hecha sin conexión no se repite al conectar
  if (enviando || !dispositivo || actualizando) return;
  enviando = true;
  try {
    while (Object.keys(pendiente).length && dispositivo) {
      // La placa recibe hasta ~250 caracteres por mensaje: si hay mucho junto, va en varios
      const partes = []; let txt = '';
      for (const [k, v] of Object.entries(pendiente)) {
        const par = `${k}=${v}`;
        if (txt && txt.length + par.length + 1 > 240) { partes.push(txt); txt = ''; }
        txt = txt ? `${txt};${par}` : par;
      }
      if (txt) partes.push(txt);
      pendiente = {};
      for (const p of partes) await dispositivo.writeCharacteristicWithResponseForService(SERVICIO, CAR_CONFIG, encodeBase64(p));
    }
  } catch (e) {
    // se pierde este cambio; el próximo lo corrige
  }
  enviando = false;
};

// ---- Botones del gamepad (firmware 1.7+): rápido y sin respuesta ----
export const enviarBoton = (b) => {
  anotarBoton(b);
  if (!dispositivo || actualizando) return;
  dispositivo.writeCharacteristicWithoutResponseForService(SERVICIO, CAR_BOTON, encodeBase64(b)).catch(() => {});
};

// ---- Dibujo (firmware 1.8+): 'F' cuadro entero, 'P' pixeles sueltos, 'C' borrar ----
let colaDib = Promise.resolve();
export const enviarDibujo = (bytes) => {
  anotarDibujo(bytes, !!dispositivo);
  mandarDibujo(bytes);
};
const mandarDibujo = (bytes) => {
  if (!dispositivo || actualizando) return;
  const d = dispositivo, b64 = aBase64(bytes);
  colaDib = colaDib.then(() => d.writeCharacteristicWithoutResponseForService(SERVICIO, CAR_DIBUJO, b64)).catch(() => {});
};

// ---- Editor (firmware 1.10+): el proyecto viaja en partes por la característica de dibujo ----
// 'J' offset(2) datos... y al final 'K' largo(2) ir(4) pausa(1): la matriz lo arma, lo guarda y salta a "ir"
export const enviarProyecto = (bytes, irMs = 0, pausa = false) => {
  const PARTE = 360, envios = [];
  for (let o = 0; o < bytes.length; o += PARTE) {
    const p = new Uint8Array(3 + Math.min(PARTE, bytes.length - o));
    p[0] = 74; p[1] = o & 255; p[2] = o >> 8; p.set(bytes.subarray(o, o + PARTE), 3); envios.push(p);
  }
  const ir = Math.max(0, Math.round(irMs));
  envios.push(new Uint8Array([75, bytes.length & 255, bytes.length >> 8, ir & 255, (ir >> 8) & 255, (ir >> 16) & 255, (ir >>> 24) & 255, pausa ? 1 : 0]));
  anotarProyecto(envios, !!dispositivo);
  return mandarPaquetesProyecto(envios);
};
const mandarPaquetesProyecto = (envios) => {
  if (!dispositivo || actualizando) return Promise.resolve(false);
  const d = dispositivo;
  const r = colaDib.then(async () => {
    for (const p of envios) await d.writeCharacteristicWithResponseForService(SERVICIO, CAR_DIBUJO, aBase64(p));
    return true;
  }).catch(() => false);
  colaDib = r.then(() => {});
  return r;
};

// ---- Actualización OTA por Bluetooth (copiado del flujo de VitaLink) ----
// tamanoFinal: si viene, "bytes" está comprimido (deflate) y la placa (1.10.1+) lo descomprime al vuelo
// lento = true: menos paquetes en vuelo y más chicos (para reintentar cuando se corta)
export const actualizarFirmware = async (bytes, alProgreso, tamanoFinal = 0, lento = false) => {
  let etapa = 'arrancar', pct = 0, ultimoMsg = '';
  if (!dispositivo) throw new Error('La matriz no está conectada');
  actualizando = true;
  let listoOk, listoErr, finOk, finErr;
  const listo = new Promise((res, rej) => { listoOk = res; listoErr = rej; });
  const fin = new Promise((res, rej) => { finOk = res; finErr = rej; });

  const sub = dispositivo.monitorCharacteristicForService(SERVICIO, CAR_OTA_CONTROL, (err, c) => {
    if (err || !c?.value) return;
    const msg = decodeBase64(c.value).trim();
    ultimoMsg = msg;
    if (msg === 'READY') listoOk(true);
    else if (msg === 'OK') finOk(true);
    else if (msg.startsWith('ERR')) {
      const e = new Error(`La matriz reportó un error (${msg})`);
      listoErr(e); finErr(e);
    }
  });

  try {
    const total = bytes.byteLength;
    let mtu = dispositivo.mtu || 256;
    try { const d = await dispositivo.requestMTU(517); if (d?.mtu) mtu = d.mtu; } catch (e) {}
    if (!lento) { try { await dispositivo.requestConnectionPriority(1); } catch (e) {} }
    await new Promise((r) => setTimeout(r, 1200));   // que Android termine de acomodar MTU/prioridad y las notificaciones   // que Android habilite las notificaciones

    await dispositivo.writeCharacteristicWithResponseForService(SERVICIO, CAR_OTA_CONTROL, encodeBase64(tamanoFinal ? `OPENZ:${total}:${tamanoFinal}` : `OPEN:${total}`));
    await Promise.race([listo, new Promise((_, rej) => setTimeout(() => rej(new Error('La matriz no respondió (READY)')), 10000))]);

    // Bloques del tamaño máximo que entra en un paquete (MTU - 3) y codificados de antemano
    etapa = 'datos';
    const BLOQUE = Math.max(20, Math.min(lento ? 240 : 509, mtu - 3));
    const bloques = [];
    for (let ofs = 0; ofs < total; ofs += BLOQUE) {
      const trozo = bytes.subarray(ofs, Math.min(ofs + BLOQUE, total));
      bloques.push(encodeBase64(String.fromCharCode.apply(null, trozo)));
    }

    // Envío en tubería: varias escrituras sin respuesta en vuelo a la vez (Android las encola),
    // y cada tanto una con respuesta para no desbordar a la placa.
    const EN_VUELO = lento ? 4 : 16;
    const SINCRO_CADA = lento ? 24 : 80;
    let pendientes = [];
    for (let n = 0; n < bloques.length; n++) {
      if (!dispositivo) throw new Error('Se cortó el Bluetooth durante la actualización');
      const ultimo = n === bloques.length - 1;
      if (ultimo || (n + 1) % SINCRO_CADA === 0) {
        await Promise.all(pendientes);
        pendientes = [];
        await dispositivo.writeCharacteristicWithResponseForService(SERVICIO, CAR_OTA_DATOS, bloques[n]);
      } else {
        pendientes.push(dispositivo.writeCharacteristicWithoutResponseForService(SERVICIO, CAR_OTA_DATOS, bloques[n]));
        if (pendientes.length >= EN_VUELO) await pendientes.shift();
      }
      pct = Math.round(((n + 1) / bloques.length) * 100);
      if (n % 8 === 0 || ultimo) alProgreso(Math.round(((n + 1) / bloques.length) * 100));
    }
    await Promise.all(pendientes);

    etapa = 'terminar';
    await dispositivo.writeCharacteristicWithResponseForService(SERVICIO, CAR_OTA_CONTROL, encodeBase64('DONE'));
    await Promise.race([fin, new Promise((res) => setTimeout(() => res(true), tamanoFinal ? 9000 : 5000))]);
  } catch (e) {
    try {
      await dispositivo?.writeCharacteristicWithResponseForService(SERVICIO, CAR_OTA_CONTROL, encodeBase64('ABORT'));
    } catch (e2) {}
    actualizando = false;
    const cortado = !dispositivo || /write failed|disconnect|not connected|cancel/i.test(e.message || '');
    const txt = e.message && e.message.startsWith('La matriz') ? e.message
      : `${cortado ? 'se cortó el Bluetooth' : 'error'} al ${etapa === 'arrancar' ? 'empezar' : etapa === 'datos' ? `mandar los datos (${pct}%)` : 'terminar'}`;
    const err = new Error(`${txt}${ultimoMsg ? ` · placa: ${ultimoMsg}` : ''}`);
    err.etapa = etapa; err.detalle = e.message;
    throw err;
  } finally {
    try { sub.remove(); } catch (e) {}
  }
  // La matriz se reinicia sola; la reconexión automática la vuelve a encontrar
  setTimeout(() => { actualizando = false; }, 8000);
};

// Estado del Bluetooth del celular: si se apaga avisamos, y al prenderse se reconecta solo
setTimeout(() => manager.onStateChange((st) => {
  btPrendido = st === State.PoweredOn;
  if (st === State.PoweredOff) {
    buscando = false;
    alCambiar({ estado: 'sin_bluetooth' });
  } else if (st === State.PoweredOn && !dispositivo && !usuarioDesconecto) {
    programarReintento(300);
  }
}, true), 0);

// Al volver a la app (estaba en segundo plano) se reconecta si hace falta
AppState.addEventListener('change', (st) => {
  if (st === 'active' && !dispositivo && !usuarioDesconecto) programarReintento(200);
});

