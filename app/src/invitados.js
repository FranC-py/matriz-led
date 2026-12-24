// Invitados: tus amigos escanean el QR, se abre una página y juegan desde su celu.
// Su celu y el tuyo se hablan por internet (un servidor MQTT público) y tu app le pasa todo a la matriz
// por Bluetooth. Acá está la fila con los turnos.
import { crearCliente, SERVIDORES } from './mqtt';

// ¡NO cambiar! Va dentro del QR: si cambia, el QR deja de servir.
export const SALA = '7pyqr3pr';
export const URL_QR = `https://franc-py.github.io/matriz-led/#j=${SALA}`;
const ENTRADA = `mled/${SALA}/in`;
const salida = (id) => `mled/${SALA}/o/${id}`;

const MAX_FILA = 12;
const SEG_ELEGIR = 15;      // para elegir el juego
const SEG_INACTIVO = 30;    // sin tocar nada en tu turno (con gente esperando) -> pierde el turno
const SEG_PERDIDO = 8;      // el celu dejó de avisar (cerró la página, se quedó sin señal)
const SEG_PAUSA = 60;       // tocaste algo en tu app: los invitados esperan
const SEG_GRACIA = 15;      // se terminó el tiempo en el medio de una partida

// m: lo que la app le da a este módulo
//   prendida() -> bool · juego() -> { gs, pts, rec, jg } · mostrar(texto) · jugar(n) · terminar() · boton(c)
//   cantJuegos · alCambiar(resumen)
export function crearInvitados(m) {
  let activo = false, turnoSeg = 120;
  let fila = [];               // { id, nombre, visto, srv }
  let turno = 'nada';          // 'nada' | 'elegir' | 'jugando'
  let turnoDesde = 0, turnoHasta = 0, ultimoToque = 0, pausaHasta = 0, habiaEsperando = false;
  const resultados = new Map();  // id -> { pts, motivo }
  let clientes = [], servidorOk = [false, false], ultimoPing = 0;

  const ahora = () => Date.now();
  const resumen = () => {
    const j = turno !== 'nada' && fila[0];
    m.alCambiar && m.alCambiar({
      enFila: fila.length, jugando: j ? (j.nombre || 'ALGUIEN') : '',
      resta: turno === 'jugando' ? Math.max(0, Math.round((turnoHasta - ahora()) / 1000)) : 0,
      internet: servidorOk.some(Boolean), activo,
    });
  };

  const responder = (g) => {
    const c = clientes[g.srv];
    if (!c) return;
    c.publicar(salida(g.id), JSON.stringify(estadoPara(g.id)));
  };
  const estadoPara = (id) => {
    const i = fila.findIndex((x) => x.id === id);
    const jj = m.juego();
    let f;
    if (!activo) f = 'cerrado';
    else if (!m.prendida()) f = 'apagada';
    else if (i === 0 && turno === 'elegir') f = 'elegir';
    else if (i === 0 && turno === 'jugando') f = 'jugando';
    else if (i >= 0) f = 'fila';
    else if (resultados.has(id)) f = 'fin';
    else f = 'fuera';
    let resta = 0;
    if (turno === 'elegir') resta = SEG_ELEGIR - Math.floor((ahora() - turnoDesde) / 1000);
    else if (turno === 'jugando') resta = Math.floor((turnoHasta - ahora()) / 1000);
    const r = resultados.get(id);
    return {
      f, pos: i, n: fila.length, resta: Math.max(0, resta), turno: turnoSeg, jg: jj.jg, gs: jj.gs, pts: jj.pts, rec: jj.rec,
      ahora: turno !== 'nada' && fila[0] ? fila[0].nombre : '', pausa: pausaHasta > ahora() ? Math.ceil((pausaHasta - ahora()) / 1000) : 0,
      otros: fila.length - (i >= 0 ? 1 : 0), rpts: r ? r.pts : 0, rmot: r ? r.motivo : '',
    };
  };
  const avisarATodos = () => fila.forEach(responder);

  const terminarTurno = (motivo, vuelvePrimero = false) => {
    if (turno === 'nada' || !fila.length) { turno = 'nada'; return; }
    const g = fila[0];
    if (!vuelvePrimero) {
      resultados.set(g.id, { pts: turno === 'jugando' ? m.juego().pts : 0, motivo });
      fila.shift();
      responder(g);
    }
    turno = 'nada';
    if (!fila.length || vuelvePrimero) m.terminar();
    avisarATodos();
    resumen();
  };
  const empezarTurno = () => {
    turno = 'elegir'; turnoDesde = ahora(); ultimoToque = ahora();
    m.mostrar(fila[0].nombre ? `TURNO DE ${fila[0].nombre}` : 'SIGUIENTE JUGADOR');
    avisarATodos();
    resumen();
  };
  const elegirJuego = (jg) => {
    if (turno !== 'elegir') return;
    if (!(jg >= 0 && jg < m.cantJuegos)) jg = Math.floor(Math.random() * m.cantJuegos);
    m.jugar(jg);
    turno = 'jugando'; turnoDesde = ahora(); turnoHasta = ahora() + turnoSeg * 1000; ultimoToque = ahora();
    responder(fila[0]);
    resumen();
  };

  const limpiarNombre = (n) => String(n || '').toUpperCase().normalize('NFD').replace(/[\u0300-\u036f]/g, '')
    .replace(/Ñ/g, 'N').replace(/[^A-Z0-9 ]/g, '').trim().slice(0, 10);

  const recibir = (srv, texto) => {
    let msg; try { msg = JSON.parse(texto); } catch (e) { return; }
    const id = String(msg.id || '').slice(0, 16);
    if (id.length < 4) return;
    let g = fila.find((x) => x.id === id);
    if (g) {
      g.visto = ahora(); g.srv = srv;
      // Con el joystick directo (Bluetooth) los botones no pasan por acá: avisa cuántos tocó
      if (typeof msg.tq === 'number' && msg.tq !== g.tq) { if (g.tq !== undefined && fila[0] === g) ultimoToque = ahora(); g.tq = msg.tq; }
    }
    switch (msg.t) {
      case 'fila':
        if (!activo) break;
        resultados.delete(id);
        if (!g) {
          if (fila.length >= MAX_FILA) { clientes[srv]?.publicar(salida(id), JSON.stringify({ f: 'llena' })); return; }
          g = { id, nombre: '', visto: ahora(), srv };
          fila.push(g);
        }
        g.nombre = limpiarNombre(msg.n);
        resumen();
        break;
      case 'salir':
        if (fila[0] === g && turno !== 'nada') terminarTurno('Saliste');
        else if (g) fila = fila.filter((x) => x !== g);
        resultados.delete(id);
        resumen();
        break;
      case 'g':
        if (fila[0] === g) elegirJuego(Number(msg.g));
        break;
      case 'b':
        if (fila[0] === g && turno === 'jugando' && 'UDLRA'.includes(msg.c) && String(msg.c).length === 1) {
          ultimoToque = ahora();
          m.boton(msg.c);
        }
        return;   // los botones no necesitan respuesta (va rápido)
      default: break;   // 'hb': solo avisa que sigue ahí
    }
    tick();
    if (g || msg.t === 'hb' || msg.t === 'salir') responder(g || { id, srv });
  };

  // Se llama seguido (cada mensaje y cada segundo): la fila avanza sola
  const tick = () => {
    const t = ahora();
    // Servidores: reconectar y mantener vivos
    clientes.forEach((c) => c.reconectar());
    if (t - ultimoPing > 25000) { ultimoPing = t; clientes.forEach((c) => c.ping()); }
    if (!activo) return;
    // Celus que se fueron
    for (let i = fila.length - 1; i >= 0; i--) {
      if (t - fila[i].visto > SEG_PERDIDO * 1000) {
        if (i === 0 && turno !== 'nada') terminarTurno('Se cortó la conexión');
        else { fila.splice(i, 1); resumen(); }
      }
    }
    if (!m.prendida()) { if (turno !== 'nada') terminarTurno('', true); return; }
    if (pausaHasta && t >= pausaHasta) pausaHasta = 0;
    if (turno === 'nada') { if (fila.length && !pausaHasta) empezarTurno(); return; }
    if (turno === 'elegir') { if (t - turnoDesde > SEG_ELEGIR * 1000) elegirJuego(-1); return; }
    const hayEsperando = fila.length > 1;
    if (hayEsperando && !habiaEsperando) ultimoToque = t;
    habiaEsperando = hayEsperando;
    if (!hayEsperando) { if (turnoHasta - t < 30000) turnoHasta = t + 30000; resumen(); return; }
    if (t - ultimoToque > SEG_INACTIVO * 1000) { terminarTurno('No tocaste nada'); return; }
    if (t >= turnoHasta) {
      const { gs } = m.juego();
      if (!(gs === 1 || gs === 2) || t - turnoHasta > SEG_GRACIA * 1000) terminarTurno('Se terminó tu tiempo');
    }
    resumen();
  };

  return {
    tick,
    // Abre o cierra la sala (se conecta a los servidores)
    abrir(si, segundos) {
      turnoSeg = Math.max(30, Math.min(600, segundos || 120));
      if (si === activo && (si ? clientes.length : !clientes.length)) { resumen(); return; }
      activo = si;
      if (si) {
        clientes = SERVIDORES.map((url, k) => crearCliente(url, {
          alEstado: (ok) => { servidorOk[k] = ok; if (ok) clientes[k].suscribir(ENTRADA); resumen(); },
          alMensaje: (topico, texto) => { if (topico === ENTRADA) recibir(k, texto); },
        }));
      } else {
        if (turno !== 'nada') terminarTurno('Se cerró');
        avisarATodos();
        fila = []; turno = 'nada';
        clientes.forEach((c) => c.cerrar());
        clientes = []; servidorOk = [false, false];
        m.terminar();
      }
      resumen();
    },
    duracion(segundos) { turnoSeg = Math.max(30, Math.min(600, segundos)); },
    pasarTurno() { if (turno !== 'nada') terminarTurno('El dueño pasó el turno'); },
    // Tocaste algo en tu app que cambia la matriz: vuelve lo tuyo y los invitados esperan
    duenoToca() {
      if (turno === 'nada') return;
      terminarTurno('', true);
      pausaHasta = ahora() + SEG_PAUSA * 1000;
      avisarATodos();
    },
    jugando: () => turno !== 'nada',
  };
}
