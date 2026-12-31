// Mini matriz SIMULADA: el mismo motor del firmware (panel.cpp compilado a WebAssembly) corriendo en el
// celu. Se usa cuando la matriz no está conectada, así se puede armar y ver todo sin ella.
// Recibe exactamente lo mismo que la matriz (configuración, dibujos, proyectos del editor) vía espejo.js.
import React, { useEffect, useMemo, useRef, memo } from 'react';
import { View } from 'react-native';
import { WebView } from 'react-native-webview';
import MOTOR from './motor';
import { espejo, escucharEspejo } from '../espejo';
import { horaLocal } from '../ble';

import { encode } from 'base-64';
const aB64 = (bytes) => { let s = ''; for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i]); return encode(s); };
const aTexto = (cfg) => Object.entries(cfg).filter(([k]) => k !== 'cal' && k !== 'diag' && k !== 'pv')
  .map(([k, v]) => `${k}=${v}`).join(';');

// Página que corre dentro del WebView: carga el motor y dibuja ~30 cuadros por segundo
const pagina = (ancho, alto) => `<!doctype html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<style>html,body{margin:0;background:#050506;overflow:hidden}canvas{display:block;width:${ancho}px;height:${alto}px}</style>
</head><body><canvas id="c"></canvas><script>
(function(){
  var W = 15, H = 20, dpr = window.devicePixelRatio || 1, c = document.getElementById('c'), g = c.getContext('2d');
  c.width = Math.round(${ancho} * dpr); c.height = Math.round(${alto} * dpr);
  var lado = c.width / W, e = null, mem = null, cola = [], on = 1, bri = 150, activo = true;
  function bytes(b64){ var s = atob(b64), u = new Uint8Array(s.length); for (var i = 0; i < s.length; i++) u[i] = s.charCodeAt(i); return u; }
  function aplicar(m){
    if (!e) { cola.push(m); return; }
    var buf = new Uint8Array(e.memory.buffer), p = e.sim_entrada();
    if (m.t === 'cfg') {
      var s = m.s; if (!s) return;
      s.split(';').forEach(function(par){ var k = par.split('=')[0], v = parseInt(par.split('=')[1], 10); if (k === 'on') on = v; if (k === 'bri') bri = v; });
      var n = Math.min(s.length, 4000); for (var i = 0; i < n; i++) buf[p + i] = s.charCodeAt(i) & 255; e.sim_config(n);
    } else if (m.t === 'pq') { var b = bytes(m.b); buf.set(b, p); e.sim_paquete(b.length); }
    else if (m.t === 'bt') e.sim_boton(m.c.charCodeAt(0));
    else if (m.t === 'activo') activo = m.v;
  }
  window.recibir = function(lista){ lista.forEach(aplicar); };
  function dibujar(){
    if (e && activo) {
      var hay = e.sim_tick(Math.floor(performance.now()) >>> 0);
      var px = new Uint8Array(e.memory.buffer, e.sim_salida(), W * H * 3);
      var k = !hay ? 0 : (on && bri ? 0.4 + 0.6 * Math.min(1, bri / 200) : 0.8);   // apagada pero en la cuenta de Año Nuevo: se ve igual
      g.fillStyle = '#050506'; g.fillRect(0, 0, c.width, c.height);
      var gap = Math.max(1, lado * 0.12);
      for (var y = 0; y < H; y++) for (var x = 0; x < W; x++) {
        var i = (y * W + x) * 3, r = px[i] * k, gg = px[i + 1] * k, b = px[i + 2] * k;
        if (r + gg + b < 8) g.fillStyle = '#141419'; else g.fillStyle = 'rgb(' + (r | 0) + ',' + (gg | 0) + ',' + (b | 0) + ')';
        g.fillRect(x * lado + gap / 2, y * lado + gap / 2, lado - gap, lado - gap);
      }
    }
    setTimeout(function(){ requestAnimationFrame(dibujar); }, 28);
  }
  WebAssembly.instantiate(bytes(${JSON.stringify(MOTOR)}), { wasi_snapshot_preview1: new Proxy({}, { get: function(){ return function(){ return 0; }; } }) })
    .then(function(r){
      e = r.instance.exports; if (e._initialize) e._initialize();
      e.sim_iniciar((Math.random() * 1e9) | 0);
      var c2 = cola; cola = []; c2.forEach(aplicar);
      window.ReactNativeWebView && window.ReactNativeWebView.postMessage('listo');
      dibujar();
    }).catch(function(err){ window.ReactNativeWebView && window.ReactNativeWebView.postMessage('error:' + err); });
})();
</script></body></html>`;

function Simulador({ ancho = 120, activo = true }) {
  const lado = ancho / 15, alto = lado * 20;
  const web = useRef(null);
  const listo = useRef(false);
  const html = useMemo(() => pagina(ancho, alto), [ancho, alto]);
  const mandar = (lista) => {
    if (!web.current || !listo.current || !lista.length) return;
    web.current.injectJavaScript(`window.recibir(${JSON.stringify(lista)});true;`);
  };
  // Al cargar: todo el estado que tiene la matriz (o tendría)
  const alCargar = () => {
    listo.current = true;
    const lista = [{ t: 'cfg', s: aTexto({ ...espejo.config, hora: horaLocal() }) }];
    espejo.dibujo.forEach((b) => lista.push({ t: 'pq', b: aB64(b) }));
    if (espejo.proyecto) espejo.proyecto.forEach((b) => lista.push({ t: 'pq', b: aB64(b) }));
    // el proyecto vuelve a empezar desde donde iba la escena
    if (espejo.config.esc != null) lista.push({ t: 'cfg', s: `esc=${espejo.config.esc}` });
    mandar(lista);
  };
  useEffect(() => escucharEspejo((ev) => {
    const lista = [];
    if (ev.config && !ev.desdeMatriz) lista.push({ t: 'cfg', s: aTexto(ev.config) });
    if (ev.paquetes) ev.paquetes.forEach((b) => lista.push({ t: 'pq', b: aB64(b) }));
    if (ev.boton) lista.push({ t: 'bt', c: ev.boton });
    mandar(lista);
  }), []);
  useEffect(() => { mandar([{ t: 'activo', v: !!activo }]); }, [activo]);

  return (
    <View style={{ width: ancho, height: alto, backgroundColor: '#050506' }} pointerEvents="none">
      <WebView ref={web} source={{ html }} originWhitelist={['*']} javaScriptEnabled scrollEnabled={false}
        style={{ width: ancho, height: alto, backgroundColor: '#050506' }} androidLayerType="hardware"
        onMessage={(ev) => { if (ev.nativeEvent.data === 'listo') alCargar(); }}
        overScrollMode="never" showsHorizontalScrollIndicator={false} showsVerticalScrollIndicator={false} />
    </View>
  );
}
export default memo(Simulador);
