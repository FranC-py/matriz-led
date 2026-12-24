// Cada cuánto cambian solas las animaciones: rápidos + tiempo a medida (de 1 segundo a 10 horas)
import React, { useState } from 'react';
import { View, Text, TouchableOpacity, TextInput, StyleSheet, Vibration } from 'react-native';

const RAPIDOS = [[0, 'No'], [1, '1 s'], [3, '3 s'], [10, '10 s'], [30, '30 s'], [300, '5 min'], [3600, '1 h']];
const UNIDADES = [[1, 'segundos'], [60, 'minutos'], [3600, 'horas']];
const MAX = 36000;   // 10 horas
const tocar = () => { try { Vibration.vibrate(10); } catch (e) {} };

export const formatoTiempo = (s) => {
  if (!s) return 'No cambian solas';
  if (s < 60) return `${s} ${s === 1 ? 'segundo' : 'segundos'}`;
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), sg = s % 60;
  return [h && `${h} h`, m && `${m} min`, sg && `${sg} s`].filter(Boolean).join(' ');
};

export default function Rotacion({ C, valor, onCambio }) {
  const [num, setNum] = useState('');
  const [unidad, setUnidad] = useState(60);
  const [error, setError] = useState('');
  const poner = () => {
    const n = parseFloat(num.replace(',', '.'));
    if (!(n > 0)) { setError('Escribí un número'); return; }
    const s = Math.round(n * unidad);
    if (s < 1) { setError('Lo mínimo es 1 segundo'); return; }
    if (s > MAX) { setError('Lo máximo es 10 horas'); return; }
    setError(''); setNum(''); tocar(); onCambio(s);
  };
  return (
    <View>
      <View style={[e.actual, { backgroundColor: valor ? '#2A0F22' : C.sup2, borderColor: valor ? C.acento : C.borde }]}>
        <Text style={{ color: C.suave, fontSize: 12, fontWeight: '800', letterSpacing: .8 }}>CAMBIAN SOLAS CADA</Text>
        <Text style={{ color: C.texto, fontSize: 22, fontWeight: '900', marginTop: 2 }}>{valor ? formatoTiempo(valor) : 'No cambian solas'}</Text>
      </View>
      <View style={e.fila}>
        {RAPIDOS.map(([s, t]) => (
          <TouchableOpacity key={s} onPress={() => { tocar(); onCambio(s); }}
            style={[e.chip, { backgroundColor: C.sup2, borderColor: valor === s ? C.acento : C.borde }, valor === s && { backgroundColor: '#2A0F22' }]}>
            <Text style={{ color: valor === s ? C.texto : C.suave, fontWeight: '700', fontSize: 13 }}>{t}</Text>
          </TouchableOpacity>
        ))}
      </View>
      <Text style={{ color: C.suave, fontSize: 12, fontWeight: '800', letterSpacing: .8, marginTop: 14 }}>A MEDIDA</Text>
      <View style={[e.fila, { alignItems: 'center' }]}>
        <TextInput style={[e.entrada, { color: C.texto, borderColor: C.borde }]} value={num} onChangeText={(t) => { setNum(t.replace(/[^0-9.,]/g, '')); setError(''); }}
          keyboardType="decimal-pad" placeholder="Ej: 45" placeholderTextColor={C.suave} maxLength={6} onSubmitEditing={poner} returnKeyType="done" />
        {UNIDADES.map(([u, t]) => (
          <TouchableOpacity key={u} onPress={() => setUnidad(u)} style={[e.chip, { backgroundColor: C.sup2, borderColor: unidad === u ? C.acento2 : C.borde }]}>
            <Text style={{ color: unidad === u ? C.texto : C.suave, fontWeight: '700', fontSize: 13 }}>{t}</Text>
          </TouchableOpacity>
        ))}
      </View>
      <TouchableOpacity style={[e.poner, { backgroundColor: C.acento }]} onPress={poner}>
        <Text style={{ color: '#fff', fontWeight: '800', fontSize: 15 }}>Poner{num ? `: cada ${num} ${UNIDADES.find((x) => x[0] === unidad)[1]}` : ''}</Text>
      </TouchableOpacity>
      {!!error && <Text style={{ color: C.amarillo, fontSize: 13, marginTop: 6 }}>{error}</Text>}
      <Text style={{ color: C.suave, fontSize: 12, marginTop: 6 }}>De 1 segundo a 10 horas.</Text>
    </View>
  );
}

const e = StyleSheet.create({
  actual: { borderRadius: 18, borderWidth: 1, padding: 12, marginTop: 4 },
  fila: { flexDirection: 'row', flexWrap: 'wrap', gap: 7, marginTop: 10 },
  chip: { paddingHorizontal: 12, paddingVertical: 9, borderRadius: 20, borderWidth: 1 },
  entrada: { width: 86, height: 42, borderWidth: 1, borderRadius: 14, paddingHorizontal: 12, fontSize: 17, fontWeight: '800', backgroundColor: '#0B0B14' },
  poner: { borderRadius: 14, paddingVertical: 12, alignItems: 'center', marginTop: 10 },
});
