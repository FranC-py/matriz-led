// Pestaña "Dibujo": pintar con el dedo en una grilla de 15x20 que se ve al instante en la matriz,
// cargar dibujos listos (emojis), una foto de la galería y guardar los propios.
import React, { useEffect, useRef, useState, memo } from 'react';
import { View, Text, TouchableOpacity, StyleSheet, PanResponder, Alert, Vibration, ScrollView } from 'react-native';
import * as ImagePicker from 'expo-image-picker';
import { manipulateAsync, SaveFormat } from 'expo-image-manipulator';
import jpeg from 'jpeg-js';
import { decode as decodeBase64 } from 'base-64';
import Deslizador from './Deslizador';
import { enviarDibujo } from './ble';
import { W, H, N, codificar, pixeles, aHex, deHex } from './rgb444';
import { EMOJIS } from './emojis';

const COLORES = [[255, 255, 255], [255, 0, 0], [255, 120, 0], [255, 220, 0], [0, 255, 60], [0, 200, 255], [0, 40, 255], [160, 0, 255], [255, 0, 160]];
const hueARgb = (h) => { const f = (n) => { const k = (n + h / 60) % 6; return Math.round(255 * (1 - Math.max(0, Math.min(k, 4 - k, 1)))); }; return [f(5), f(3), f(1)]; };
const q4 = (v) => (v >> 4) * 17;   // la matriz usa 16 niveles por color
const tocar = () => { try { Vibration.vibrate(10); } catch (e) {} };

export default function Lienzo({ C, guardados = [], onGuardados, inicial, onCambio }) {
  const [px, setPx] = useState(() => (inicial && inicial.length === N * 3 ? deHex(inicial) : new Uint8Array(N * 3)));
  const [color, setColor] = useState([255, 0, 0]);
  const [goma, setGoma] = useState(false);
  const [hue, setHue] = useState(0);
  const [ancho, setAncho] = useState(300);
  const anchoRef = useRef(300);
  anchoRef.current = ancho;
  const ref = useRef(null);
  const origen = useRef({ x: 0, y: 0 });
  const pxRef = useRef(px);
  const pendientes = useRef(new Map());
  const pintando = useRef({ color, goma });
  pintando.current = { color, goma };

  // Al entrar: la matriz muestra este dibujo
  useEffect(() => { enviarDibujo(codificar(pxRef.current)); }, []);

  // Manda los pixeles pintados de a tandas (rápido y sin trabar el Bluetooth)
  useEffect(() => {
    const t = setInterval(() => {
      if (!pendientes.current.size) return;
      const lista = [...pendientes.current.entries()].map(([i, c]) => [i, c[0], c[1], c[2]]);
      pendientes.current.clear();
      for (let k = 0; k < lista.length; k += 100) enviarDibujo(pixeles(lista.slice(k, k + 100)));
    }, 50);
    return () => clearInterval(t);
  }, []);

  const actualizar = (nuevo, mandarTodo) => {
    pxRef.current = nuevo;
    setPx(nuevo);
    if (mandarTodo) enviarDibujo(codificar(nuevo));
    onCambio && onCambio(aHex(nuevo));
  };

  const pintarEn = (pageX, pageY) => {
    const lado = anchoRef.current / W;
    const x = Math.floor((pageX - origen.current.x) / lado), y = Math.floor((pageY - origen.current.y) / lado);
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    const i = y * W + x;
    const c = pintando.current.goma ? [0, 0, 0] : pintando.current.color.map(q4);
    const a = pxRef.current;
    if (a[i * 3] === c[0] && a[i * 3 + 1] === c[1] && a[i * 3 + 2] === c[2]) return;
    const nuevo = new Uint8Array(a);
    nuevo[i * 3] = c[0]; nuevo[i * 3 + 1] = c[1]; nuevo[i * 3 + 2] = c[2];
    pxRef.current = nuevo;
    setPx(nuevo);
    pendientes.current.set(i, c);
  };

  const pan = useRef(PanResponder.create({
    onStartShouldSetPanResponder: () => true,
    onMoveShouldSetPanResponder: () => true,
    onPanResponderTerminationRequest: () => false,
    onPanResponderGrant: (e) => {
      const { pageX, pageY } = e.nativeEvent;
      ref.current?.measure((fx, fy, w, h, px0, py0) => { origen.current = { x: px0, y: py0 }; pintarEn(pageX, pageY); });
    },
    onPanResponderMove: (e) => pintarEn(e.nativeEvent.pageX, e.nativeEvent.pageY),
    onPanResponderRelease: () => onCambio && onCambio(aHex(pxRef.current)),
  })).current;

  const limpiar = () => { tocar(); actualizar(new Uint8Array(N * 3), true); };
  const rellenar = () => {
    tocar();
    const c = color.map(q4), n = new Uint8Array(N * 3);
    for (let i = 0; i < N; i++) { n[i * 3] = c[0]; n[i * 3 + 1] = c[1]; n[i * 3 + 2] = c[2]; }
    actualizar(n, true);
  };
  const guardar = () => {
    tocar();
    if (guardados.length >= 12) return Alert.alert('Dibujos', 'Podés guardar hasta 12. Mantené apretado uno para borrarlo.');
    onGuardados([...guardados, aHex(pxRef.current)]);
  };

  const desdeImagen = async () => {
    try {
      const r = await ImagePicker.launchImageLibraryAsync({ mediaTypes: ['images'], allowsEditing: true, aspect: [3, 4], quality: 1 });
      if (r.canceled || !r.assets?.length) return;
      const m = await manipulateAsync(r.assets[0].uri, [{ resize: { width: W, height: H } }], { base64: true, format: SaveFormat.JPEG, compress: 1 });
      const bin = decodeBase64(m.base64);
      const bytes = new Uint8Array(bin.length);
      for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
      const img = jpeg.decode(bytes, { useTArray: true, formatAsRGBA: true });
      // Estirar el contraste y saturar un poco: en LEDs las fotos se ven lavadas
      let mn = 255, mx = 0;
      for (let i = 0; i < img.data.length; i += 4) for (let c = 0; c < 3; c++) { mn = Math.min(mn, img.data[i + c]); mx = Math.max(mx, img.data[i + c]); }
      const n = new Uint8Array(N * 3);
      for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
        const sx = Math.min(img.width - 1, Math.floor((x * img.width) / W)), sy = Math.min(img.height - 1, Math.floor((y * img.height) / H));
        const o = (sy * img.width + sx) * 4;
        const v = [0, 1, 2].map((c) => Math.max(0, Math.min(1, (img.data[o + c] - mn) / Math.max(1, mx - mn))));
        const gris = (v[0] + v[1] + v[2]) / 3;
        const sat = v.map((c) => Math.max(0, Math.min(1, gris + (c - gris) * 1.4)));
        for (let c = 0; c < 3; c++) n[(y * W + x) * 3 + c] = q4(Math.round(255 * Math.pow(sat[c], 1.3)));
      }
      actualizar(n, true);
    } catch (e) {
      Alert.alert('Imagen', `No pude cargar la imagen: ${e.message}`);
    }
  };

  const lado = ancho / W;
  return (
    <View>
      <View style={{ alignItems: 'center', marginTop: 8 }} onLayout={(e) => setAncho(Math.min(e.nativeEvent.layout.width, 330))}>
        <View ref={ref} collapsable={false} {...pan.panHandlers}
          style={{ width: ancho, height: lado * H, flexDirection: 'row', flexWrap: 'wrap', backgroundColor: '#050506', borderRadius: 8, overflow: 'hidden' }}>
          {Array.from({ length: N }, (_, i) => {
            const r = px[i * 3], g = px[i * 3 + 1], b = px[i * 3 + 2];
            return <Celda key={i} lado={lado} color={r + g + b ? `rgb(${r},${g},${b})` : '#16161C'} />;
          })}
        </View>
      </View>

      <View style={e.fila}>
        <TouchableOpacity style={[e.boton, !goma && { borderColor: C.acento, backgroundColor: '#2A0F22' }]} onPress={() => { tocar(); setGoma(false); }}><Text style={e.txt}>✏️ Lápiz</Text></TouchableOpacity>
        <TouchableOpacity style={[e.boton, goma && { borderColor: C.acento, backgroundColor: '#2A0F22' }]} onPress={() => { tocar(); setGoma(true); }}><Text style={e.txt}>🧽 Goma</Text></TouchableOpacity>
        <TouchableOpacity style={e.boton} onPress={rellenar}><Text style={e.txt}>🪣 Pintar todo</Text></TouchableOpacity>
      </View>

      <View style={e.colores}>
        {COLORES.map((c, i) => (
          <TouchableOpacity key={i} onPress={() => { tocar(); setColor(c); setGoma(false); }}
            style={[e.color, { backgroundColor: `rgb(${c[0]},${c[1]},${c[2]})` }, !goma && c.join() === color.join() && e.colorActivo]} />
        ))}
      </View>
      <Deslizador valor={hue} min={0} max={359} onCambio={(h) => { setHue(h); setColor(hueARgb(h)); setGoma(false); }}
        fondo={Array.from({ length: 60 }, (_, i) => { const [r, g, b] = hueARgb(i * 6); return <View key={i} style={{ flex: 1, backgroundColor: `rgb(${r},${g},${b})` }} />; })} />

      <View style={e.fila}>
        <TouchableOpacity style={e.boton} onPress={desdeImagen}><Text style={e.txt}>🖼️ Foto</Text></TouchableOpacity>
        <TouchableOpacity style={e.boton} onPress={guardar}><Text style={e.txt}>💾 Guardar</Text></TouchableOpacity>
        <TouchableOpacity style={e.boton} onPress={limpiar}><Text style={e.txt}>🗑️ Borrar</Text></TouchableOpacity>
      </View>

      <Text style={[e.sub, { color: C.suave }]}>Dibujos listos</Text>
      <ScrollView horizontal showsHorizontalScrollIndicator={false}>
        {EMOJIS.map(([ic, fn], i) => (
          <TouchableOpacity key={i} style={e.emoji} onPress={() => { tocar(); actualizar(fn(), true); }}>
            <Text style={{ fontSize: 26 }}>{ic}</Text>
          </TouchableOpacity>
        ))}
      </ScrollView>

      {guardados.length > 0 && (
        <>
          <Text style={[e.sub, { color: C.suave }]}>Mis dibujos (mantené para borrar)</Text>
          <ScrollView horizontal showsHorizontalScrollIndicator={false}>
            {guardados.map((h, i) => (
              <TouchableOpacity key={i} style={e.mini} onPress={() => { tocar(); actualizar(deHex(h), true); }}
                onLongPress={() => Alert.alert('Borrar dibujo', '¿Borrarlo?', [{ text: 'Cancelar', style: 'cancel' }, { text: 'Borrar', style: 'destructive', onPress: () => onGuardados(guardados.filter((_, j) => j !== i)) }])}>
                <Miniatura hex={h} />
              </TouchableOpacity>
            ))}
          </ScrollView>
        </>
      )}
    </View>
  );
}

// Cada celda solo se redibuja si cambia su color (pintar va fluido)
const Celda = memo(function Celda({ lado, color }) {
  return <View pointerEvents="none" style={{ width: lado - 2, height: lado - 2, margin: 1, borderRadius: 3, backgroundColor: color }} />;
});

// Miniatura liviana: 5x5 bloques con el color promedio de cada zona
function Miniatura({ hex }) {
  const px = deHex(hex);
  const celdas = [];
  for (let by = 0; by < 5; by++) for (let bx = 0; bx < 5; bx++) {
    let r = 0, g = 0, b = 0, n = 0;
    for (let y = by * 4; y < by * 4 + 4; y++) for (let x = bx * 3; x < bx * 3 + 3; x++) { const i = (y * W + x) * 3; r += px[i]; g += px[i + 1]; b += px[i + 2]; n++; }
    celdas.push(`rgb(${Math.round(r / n)},${Math.round(g / n)},${Math.round(b / n)})`);
  }
  return (
    <View style={{ width: 45, height: 60, flexDirection: 'row', flexWrap: 'wrap', borderRadius: 6, overflow: 'hidden' }}>
      {celdas.map((c, i) => <View key={i} style={{ width: 9, height: 12, backgroundColor: c }} />)}
    </View>
  );
}

const e = StyleSheet.create({
  fila: { flexDirection: 'row', gap: 6, marginTop: 10 },
  boton: { flex: 1, paddingVertical: 10, borderRadius: 12, borderWidth: 1, borderColor: '#24243A', alignItems: 'center' },
  txt: { color: '#F2F2F7', fontWeight: '600', fontSize: 13 },
  colores: { flexDirection: 'row', justifyContent: 'space-between', marginVertical: 10 },
  color: { width: 30, height: 30, borderRadius: 15 },
  colorActivo: { borderWidth: 3, borderColor: '#fff' },
  sub: { fontSize: 14, marginTop: 14, marginBottom: 6, fontWeight: '600' },
  emoji: { width: 52, height: 52, borderRadius: 12, borderWidth: 1, borderColor: '#24243A', alignItems: 'center', justifyContent: 'center', marginRight: 8 },
  mini: { marginRight: 8, borderRadius: 8, borderWidth: 1, borderColor: '#24243A', padding: 2 },
});
