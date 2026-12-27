// Vista en vivo de la matriz (15 x 20). Recibe los cuadros directo del Bluetooth.
// Liviana: como mucho ~12 cuadros por segundo, un solo redibujo por cuadro y solo de los
// pixeles que cambiaron (cada pixel es un componente "memo"). Pixeles cuadrados: menos trabajo de GPU.
import React, { useEffect, useRef, useState, memo } from 'react';
import { View, AppState } from 'react-native';
import { enviarConfig, escucharPantalla } from './ble';
import { decodificar, W, H, N } from './rgb444';
import Simulador from './simulador/Simulador';

const Pixel = memo(function Pixel({ lado, color }) {
  return <View style={{ width: lado - 1.5, height: lado - 1.5, margin: 0.75, backgroundColor: color }} />;
});

const APAGADO = '#141419';
// Mientras scrolleás, la vista en vivo se congela: así el scroll va fluido
let pausada = false; const alReanudar = new Set();
export const pausarPantalla = (p) => { pausada = p; if (!p) alReanudar.forEach((f) => f()); };
let tReanudar = null;
// Para poner en un ScrollView: congela la vista mientras se arrastra o sigue deslizando
export const pausaAlScrollear = {
  onScrollBeginDrag: () => { clearTimeout(tReanudar); pausarPantalla(true); },
  onScrollEndDrag: () => { clearTimeout(tReanudar); tReanudar = setTimeout(() => pausarPantalla(false), 350); },
  onMomentumScrollBegin: () => { clearTimeout(tReanudar); pausarPantalla(true); },
  onMomentumScrollEnd: () => { clearTimeout(tReanudar); tReanudar = setTimeout(() => pausarPantalla(false), 120); },
};
const aColores = (px, previo) => {
  let cambio = false;
  const c = new Array(N);
  for (let i = 0; i < N; i++) {
    const r = px[i * 3], g = px[i * 3 + 1], b = px[i * 3 + 2];
    c[i] = r + g + b < 8 ? APAGADO : `rgb(${r},${g},${b})`;
    if (c[i] !== previo[i]) cambio = true;
  }
  return cambio ? c : previo;
};

function PantallaVivo({ ancho = 150, prendida = true, fps = 8 }) {
  const [colores, setColores] = useState(() => new Array(N).fill(APAGADO));
  const pendiente = useRef(null);
  const timer = useRef(null);
  const ultimo = useRef(0);

  // Pedirle a la placa que mande la pantalla mientras esto se ve
  useEffect(() => {
    const pedir = () => { if (AppState.currentState === 'active') enviarConfig({ pv: 1 }); };
    pedir();
    const t = setInterval(pedir, 4000);
    return () => { clearInterval(t); enviarConfig({ pv: 0 }); };
  }, []);

  const programar = () => {
    if (timer.current || pausada || !pendiente.current) return;
    const espera = Math.max(0, 1000 / fps - (Date.now() - ultimo.current));
    timer.current = setTimeout(() => {
      timer.current = null;
      if (pausada) return;
      ultimo.current = Date.now();
      const b = pendiente.current; pendiente.current = null;
      if (b) setColores((prev) => aColores(decodificar(b), prev));
    }, espera);
  };
  useEffect(() => { alReanudar.add(programar); return () => alReanudar.delete(programar); }, []); // eslint-disable-line
  useEffect(() => escucharPantalla((bytes) => {
    if (bytes.length < 400) return;
    pendiente.current = bytes;
    programar();
  }), []); // eslint-disable-line
  useEffect(() => () => { if (timer.current) clearTimeout(timer.current); }, []);

  const lado = ancho / W;
  return (
    <View style={{ width: ancho, height: lado * H, backgroundColor: '#050506', flexDirection: 'row', flexWrap: 'wrap' }}>
      {colores.map((c, i) => <Pixel key={i} lado={lado} color={prendida ? c : APAGADO} />)}
    </View>
  );
}
// vivo = conectada a la matriz (lo que muestra de verdad). Si no, la mini matriz simulada en el celu.
function Pantalla({ vivo = true, activo = true, ...p }) {
  return vivo ? <PantallaVivo {...p} /> : <Simulador ancho={p.ancho || 150} activo={activo} />;
}
export default memo(Pantalla);
