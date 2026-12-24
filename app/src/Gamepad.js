// Pad de juego: cruz + botón A. Mantener apretado repite (como en el simulador).
import React, { useRef } from 'react';
import { View, Text, StyleSheet, Vibration } from 'react-native';
import { enviarBoton } from './ble';

const REPITEN = ['L', 'R', 'D'];

function Boton({ b, etiqueta, estilo, estiloTxt, repite }) {
  const rep = useRef(null);
  const [apretado, setApretado] = React.useState(false);
  const soltar = () => { clearInterval(rep.current); rep.current = null; setApretado(false); };
  return (
    <View
      style={[estilo, apretado && { opacity: 0.6, transform: [{ scale: 0.95 }] }]}
      onStartShouldSetResponder={() => true}
      onResponderTerminationRequest={() => false}
      onResponderGrant={() => {
        setApretado(true);
        try { Vibration.vibrate(10); } catch (e) {}
        enviarBoton(b);
        clearInterval(rep.current);
        if (repite) rep.current = setInterval(() => enviarBoton(b), 110);
      }}
      onResponderRelease={soltar}
      onResponderTerminate={soltar}
    >
      <Text style={estiloTxt}>{etiqueta}</Text>
    </View>
  );
}

export default function Gamepad({ repetirArriba }) {
  return (
    <View style={e.pad}>
      <View style={e.cruz}>
        <View style={e.fila}><Boton b="U" etiqueta="▲" estilo={e.flecha} estiloTxt={e.flechaTxt} repite={repetirArriba} /></View>
        <View style={e.fila}>
          <Boton b="L" etiqueta="◀" estilo={e.flecha} estiloTxt={e.flechaTxt} repite />
          <View style={e.hueco} />
          <Boton b="R" etiqueta="▶" estilo={e.flecha} estiloTxt={e.flechaTxt} repite />
        </View>
        <View style={e.fila}><Boton b="D" etiqueta="▼" estilo={e.flecha} estiloTxt={e.flechaTxt} repite={REPITEN.includes('D')} /></View>
      </View>
      <Boton b="A" etiqueta="A" estilo={e.a} estiloTxt={e.aTxt} />
    </View>
  );
}

const e = StyleSheet.create({
  pad: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between', marginTop: 14, paddingHorizontal: 2 },
  cruz: { alignItems: 'center', padding: 6, borderRadius: 120, backgroundColor: '#0E0E18', borderWidth: 1, borderColor: '#24243A' },
  fila: { flexDirection: 'row', justifyContent: 'center' },
  flecha: { width: 62, height: 58, margin: 3, borderRadius: 18, backgroundColor: '#22223A', borderWidth: 1, borderColor: '#33334D', alignItems: 'center', justifyContent: 'center' },
  flechaTxt: { color: '#D6D6EA', fontSize: 22 },
  hueco: { width: 62, height: 58, margin: 3 },
  a: { width: 104, height: 104, borderRadius: 52, backgroundColor: '#FF2D95', borderWidth: 3, borderColor: '#FF8CC9', alignItems: 'center', justifyContent: 'center', elevation: 10, shadowColor: '#FF2D95' },
  aTxt: { color: '#fff', fontSize: 38, fontWeight: '900' },
});
