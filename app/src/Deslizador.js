// Deslizador sin librerías extra.
// - Arrastrar de costado mueve el valor.
// - Un toque lo pone donde tocaste.
// - Si el dedo se mueve para arriba/abajo, se suelta y la pantalla scrollea normal.
import React, { useRef, useState } from 'react';
import { View, PanResponder, StyleSheet } from 'react-native';

export default function Deslizador({ valor, min = 0, max = 255, onCambio, onSoltar, colorRelleno = '#FF2D95', fondo, desactivado }) {
  const [ancho, setAncho] = useState(1);
  const anchoRef = useRef(1);
  const x0 = useRef(0);
  const modo = useRef(null);   // null = todavía no se sabe, 'h' = arrastre horizontal
  const cb = useRef({ onCambio, onSoltar });
  cb.current = { onCambio, onSoltar };
  const off = useRef(desactivado);
  off.current = desactivado;

  const aValor = (x) => {
    const k = Math.min(1, Math.max(0, x / anchoRef.current));
    return Math.round(min + k * (max - min));
  };

  const pan = useRef(
    PanResponder.create({
      onStartShouldSetPanResponder: () => !off.current,
      onMoveShouldSetPanResponder: () => !off.current,
      onPanResponderGrant: (e) => {
        x0.current = e.nativeEvent.locationX;
        modo.current = null;
      },
      onPanResponderMove: (_, g) => {
        if (modo.current === null && Math.abs(g.dx) > 4 && Math.abs(g.dx) >= Math.abs(g.dy)) {
          modo.current = 'h';
        }
        if (modo.current === 'h') cb.current.onCambio(aValor(x0.current + g.dx));
      },
      // Mientras no sea un arrastre horizontal, la pantalla puede quedarse con el gesto (scroll)
      onPanResponderTerminationRequest: () => modo.current !== 'h',
      onPanResponderRelease: (_, g) => {
        if (modo.current === null && Math.abs(g.dy) < 10) cb.current.onCambio(aValor(x0.current));   // toque
        modo.current = null;
        cb.current.onSoltar && cb.current.onSoltar();
      },
      onPanResponderTerminate: () => {
        modo.current = null;
        cb.current.onSoltar && cb.current.onSoltar();
      },
    })
  ).current;

  const k = (valor - min) / (max - min || 1);

  return (
    <View
      style={estilos.zona}
      onLayout={(e) => { anchoRef.current = e.nativeEvent.layout.width; setAncho(e.nativeEvent.layout.width); }}
      {...pan.panHandlers}
    >
      <View pointerEvents="none" style={[estilos.riel, fondo ? { backgroundColor: 'transparent' } : null]}>
        {fondo}
        {!fondo && <View style={[estilos.relleno, { width: `${k * 100}%`, backgroundColor: colorRelleno }]} />}
      </View>
      <View pointerEvents="none" style={[estilos.perilla, { left: Math.min(Math.max(0, k * ancho - 14), ancho - 28) }]} />
    </View>
  );
}

const estilos = StyleSheet.create({
  zona: { height: 44, justifyContent: 'center' },
  riel: { height: 12, borderRadius: 6, backgroundColor: '#24243A', overflow: 'hidden', flexDirection: 'row' },
  relleno: { height: '100%', borderRadius: 6 },
  perilla: {
    position: 'absolute', width: 28, height: 28, borderRadius: 14, backgroundColor: '#fff',
    borderWidth: 4, borderColor: '#111119', top: 8, elevation: 6,
  },
});
