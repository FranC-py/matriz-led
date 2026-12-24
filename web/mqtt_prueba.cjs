// Cliente MQTT mínimo sobre WebSocket (sirve igual en la app y en la página de los invitados).
// Solo lo necesario: conectar, suscribirse, publicar (QoS 0) y ping. Sin librerías.

const SERVIDORES = [
  'wss://broker.hivemq.com:8884/mqtt',
  'wss://broker.emqx.io:8084/mqtt',
];

const utf8 = (s) => {
  const out = [];
  for (const ch of s) {
    let c = ch.codePointAt(0);
    if (c < 0x80) out.push(c);
    else if (c < 0x800) out.push(0xc0 | (c >> 6), 0x80 | (c & 63));
    else if (c < 0x10000) out.push(0xe0 | (c >> 12), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
    else out.push(0xf0 | (c >> 18), 0x80 | ((c >> 12) & 63), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
  }
  return out;
};
const deUtf8 = (b, i = 0, fin = b.length) => {
  let s = '';
  while (i < fin) {
    const c = b[i++];
    if (c < 0x80) s += String.fromCharCode(c);
    else if (c < 0xe0) s += String.fromCharCode(((c & 31) << 6) | (b[i++] & 63));
    else if (c < 0xf0) s += String.fromCharCode(((c & 15) << 12) | ((b[i++] & 63) << 6) | (b[i++] & 63));
    else { const cp = ((c & 7) << 18) | ((b[i++] & 63) << 12) | ((b[i++] & 63) << 6) | (b[i++] & 63); s += String.fromCodePoint(cp); }
  }
  return s;
};
const largo = (n) => { const o = []; do { let d = n % 128; n = Math.floor(n / 128); if (n > 0) d |= 128; o.push(d); } while (n > 0); return o; };
const cadena = (s) => { const b = utf8(s); return [b.length >> 8, b.length & 255, ...b]; };
const paquete = (tipo, cuerpo) => new Uint8Array([tipo, ...largo(cuerpo.length), ...cuerpo]);

// alMensaje(topico, texto) · alEstado(conectado)
function crearCliente(url, { alMensaje, alEstado, keepalive = 60 } = {}) {
  let ws = null, listo = false, idPaq = 1, buffer = [];
  const subs = new Set();
  const id = 'm' + Math.random().toString(36).slice(2, 12);

  const mandar = (bytes) => { try { if (ws && ws.readyState === 1) ws.send(bytes.buffer ? bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength) : bytes); } catch (e) {} };
  const suscribir = (t) => { const p = idPaq++ & 0xffff || 1; mandar(paquete(0x82, [p >> 8, p & 255, ...cadena(t), 0])); };

  const procesar = (b) => {
    buffer.push(...b);
    while (buffer.length >= 2) {
      let mult = 1, n = 0, i = 1, d;
      do { if (i >= buffer.length) return; d = buffer[i++]; n += (d & 127) * mult; mult *= 128; } while (d & 128);
      if (buffer.length < i + n) return;
      const tipo = buffer[0] >> 4, cuerpo = buffer.slice(i, i + n);
      buffer = buffer.slice(i + n);
      if (tipo === 2) {                    // CONNACK
        if (cuerpo[1] === 0) { listo = true; subs.forEach(suscribir); alEstado && alEstado(true); }
      } else if (tipo === 3) {             // PUBLISH (QoS 0)
        const lt = (cuerpo[0] << 8) | cuerpo[1];
        const topico = deUtf8(cuerpo, 2, 2 + lt);
        alMensaje && alMensaje(topico, deUtf8(cuerpo, 2 + lt));
      }
    }
  };

  const conectar = () => {
    try { ws = new WebSocket(url, ['mqtt']); } catch (e) { alEstado && alEstado(false); return; }
    ws.binaryType = 'arraybuffer';
    buffer = []; listo = false;
    ws.onopen = () => mandar(paquete(0x10, [...cadena('MQTT'), 4, 2, keepalive >> 8, keepalive & 255, ...cadena(id)]));
    ws.onmessage = (ev) => { if (typeof ev.data !== 'string') procesar(new Uint8Array(ev.data)); };
    ws.onclose = ws.onerror = () => { if (listo || ws) { listo = false; ws = null; alEstado && alEstado(false); } };
  };
  conectar();

  return {
    get conectado() { return listo; },
    suscribir: (t) => { subs.add(t); if (listo) suscribir(t); },
    publicar: (t, texto) => { if (listo) mandar(paquete(0x30, [...cadena(t), ...utf8(texto)])); },
    ping: () => { if (listo) mandar(new Uint8Array([0xc0, 0])); },
    reconectar: () => { if (!ws) conectar(); },
    cerrar: () => { const w = ws; ws = null; listo = false; try { w && w.close(); } catch (e) {} },
  };
}
const url = process.argv[2];
const t = 'matrizled/prueba/' + Math.random().toString(36).slice(2,7);
const t0 = Date.now();
const a = crearCliente(url, { alEstado: (c) => { console.log('A', c, Date.now()-t0); if (c) a.suscribir(t); } , alMensaje: (tp, m) => { console.log('A recibe', m, 'ida y vuelta ms', Date.now() - Number(m)); process.exit(0); } });
const b = crearCliente(url, { alEstado: (c) => { console.log('B', c); if (c) setTimeout(() => b.publicar(t, String(Date.now())), 800); } });
setTimeout(() => { console.log('timeout'); process.exit(1); }, 9000);
