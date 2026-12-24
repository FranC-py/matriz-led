// Editor de "Mi fiesta": tu propia secuencia de animaciones y mensajes
import React, { useState } from 'react';
import { View, Text, TouchableOpacity, TextInput, StyleSheet, Modal, ScrollView, Vibration } from 'react-native';
import { ANIMS, normalizarTexto } from './panel';

const SEGUNDOS = [4, 8, 12, 20];
const tocar = () => { try { Vibration.vibrate(10); } catch (e) {} };

export const serializarFiesta = (items) =>
  items.map((it) => (it.t === 'a' ? `a${it.id}.${it.s}` : `t${it.txt}`)).join('|').slice(0, 235);

export default function MiFiesta({ C, items, onCambiar, onMostrar }) {
  const [eligiendo, setEligiendo] = useState(false);
  const [texto, setTexto] = useState('');

  const mover = (i, d) => {
    const j = i + d; if (j < 0 || j >= items.length) return;
    const n = [...items]; [n[i], n[j]] = [n[j], n[i]]; onCambiar(n);
  };
  const largo = serializarFiesta([...items, { t: 'a', id: 0, s: 8 }]).length;
  const lleno = items.length >= 16 || largo >= 235;

  return (
    <View>
      {items.length === 0 && <Text style={[e.ayuda, { color: C.suave }]}>Agregá animaciones y mensajes: se van a ir pasando en orden, una y otra vez.</Text>}
      {items.map((it, i) => (
        <View key={i} style={[e.fila, { borderColor: C.borde }]}>
          <Text style={e.icono}>{it.t === 'a' ? ANIMS[it.id]?.[1] : '💬'}</Text>
          <View style={{ flex: 1 }}>
            <Text style={[e.nombre, { color: C.texto }]} numberOfLines={1}>{it.t === 'a' ? ANIMS[it.id]?.[0] : `"${it.txt.replace(/\^/g, 'Ñ').replace(/\*/g, '❤')}"`}</Text>
            {it.t === 'a' && (
              <View style={e.segs}>
                {SEGUNDOS.map((s) => (
                  <TouchableOpacity key={s} onPress={() => { tocar(); onCambiar(items.map((x, j) => (j === i ? { ...x, s } : x))); }}
                    style={[e.seg, { borderColor: it.s === s ? C.acento : C.borde }]}>
                    <Text style={{ color: it.s === s ? C.texto : C.suave, fontSize: 12, fontWeight: '600' }}>{s}s</Text>
                  </TouchableOpacity>
                ))}
              </View>
            )}
          </View>
          <TouchableOpacity onPress={() => mover(i, -1)} style={e.mini}><Text style={e.miniTxt}>▲</Text></TouchableOpacity>
          <TouchableOpacity onPress={() => mover(i, 1)} style={e.mini}><Text style={e.miniTxt}>▼</Text></TouchableOpacity>
          <TouchableOpacity onPress={() => { tocar(); onCambiar(items.filter((_, j) => j !== i)); }} style={e.mini}><Text style={[e.miniTxt, { color: '#FF453A' }]}>✕</Text></TouchableOpacity>
        </View>
      ))}

      {!lleno && (
        <>
          <TouchableOpacity style={[e.agregar, { borderColor: C.acento }]} onPress={() => { tocar(); setEligiendo(true); }}>
            <Text style={{ color: C.acento, fontWeight: '700' }}>＋ Animación</Text>
          </TouchableOpacity>
          <View style={e.filaTexto}>
            <TextInput style={[e.entrada, { borderColor: C.borde, color: C.texto }]} value={texto} onChangeText={setTexto} maxLength={30}
              placeholder="＋ Mensaje (ej: CURSO 6TO B)" placeholderTextColor={C.suave} autoCapitalize="characters" />
            <TouchableOpacity style={[e.ok, { backgroundColor: C.acento }]} onPress={() => {
              const t = normalizarTexto(texto).replace(/\|/g, '').slice(0, 30);
              if (!t) return; tocar(); setTexto(''); onCambiar([...items, { t: 't', txt: t }]);
            }}><Text style={{ color: '#fff', fontWeight: '700' }}>Agregar</Text></TouchableOpacity>
          </View>
        </>
      )}

      <TouchableOpacity style={[e.mostrar, { opacity: items.length ? 1 : 0.4 }]} disabled={!items.length} onPress={() => { tocar(); onMostrar(); }}>
        <Text style={{ color: '#001318', fontWeight: '800', fontSize: 15 }}>▶ Mostrar mi fiesta</Text>
      </TouchableOpacity>

      <Modal visible={eligiendo} transparent animationType="fade" onRequestClose={() => setEligiendo(false)}>
        <View style={e.velo}>
          <View style={[e.ventana, { backgroundColor: C.tarjeta, borderColor: C.borde }]}>
            <Text style={{ color: C.texto, fontSize: 17, fontWeight: '700', marginBottom: 8 }}>Elegí una animación</Text>
            <ScrollView style={{ maxHeight: 440 }}>
              <View style={e.grilla}>
                {ANIMS.map(([n, ic], id) => (
                  <TouchableOpacity key={id} style={[e.op, { borderColor: C.borde }]}
                    onPress={() => { tocar(); setEligiendo(false); onCambiar([...items, { t: 'a', id, s: 8 }]); }}>
                    <Text style={{ fontSize: 22 }}>{ic}</Text>
                    <Text style={{ color: C.suave, fontSize: 11, textAlign: 'center' }} numberOfLines={2}>{n}</Text>
                  </TouchableOpacity>
                ))}
              </View>
            </ScrollView>
            <TouchableOpacity style={[e.agregar, { borderColor: C.borde }]} onPress={() => setEligiendo(false)}><Text style={{ color: C.texto }}>Cancelar</Text></TouchableOpacity>
          </View>
        </View>
      </Modal>
    </View>
  );
}

const e = StyleSheet.create({
  ayuda: { fontSize: 13, marginTop: 6, lineHeight: 18 },
  fila: { flexDirection: 'row', alignItems: 'center', borderWidth: 1, borderRadius: 12, padding: 8, marginTop: 8 },
  icono: { fontSize: 22, width: 34, textAlign: 'center' },
  nombre: { fontSize: 14, fontWeight: '600' },
  segs: { flexDirection: 'row', gap: 4, marginTop: 4 },
  seg: { borderWidth: 1, borderRadius: 10, paddingHorizontal: 8, paddingVertical: 3 },
  mini: { width: 32, height: 36, alignItems: 'center', justifyContent: 'center' },
  miniTxt: { color: '#F2F2F7', fontSize: 15 },
  agregar: { borderWidth: 1, borderStyle: 'dashed', borderRadius: 12, paddingVertical: 11, alignItems: 'center', marginTop: 10 },
  filaTexto: { flexDirection: 'row', gap: 6, marginTop: 8 },
  entrada: { flex: 1, borderWidth: 1, borderRadius: 12, paddingHorizontal: 10, height: 44, fontSize: 15, backgroundColor: '#0B0B14' },
  ok: { borderRadius: 12, paddingHorizontal: 14, justifyContent: 'center' },
  mostrar: { backgroundColor: '#00E5FF', borderRadius: 12, paddingVertical: 13, alignItems: 'center', marginTop: 12 },
  velo: { flex: 1, backgroundColor: 'rgba(0,0,0,0.6)', justifyContent: 'center', padding: 18 },
  ventana: { borderRadius: 18, padding: 16, borderWidth: 1 },
  grilla: { flexDirection: 'row', flexWrap: 'wrap', justifyContent: 'space-between', rowGap: 6 },
  op: { width: '31.5%', height: 70, borderWidth: 1, borderRadius: 12, alignItems: 'center', justifyContent: 'center', padding: 2 },
});
