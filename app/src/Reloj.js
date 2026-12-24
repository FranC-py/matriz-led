// Pestaña "Reloj": la hora o una cuenta regresiva (Año Nuevo, en X minutos o a una hora)
import React, { useEffect, useState } from 'react';
import { View, Text, TouchableOpacity, TextInput, StyleSheet, Vibration } from 'react-native';
import { horaLocal } from './ble';
import { normalizarTexto } from './panel';

const tocar = () => { try { Vibration.vibrate(10); } catch (e) {} };
const dos = (n) => String(n).padStart(2, '0');

export default function Reloj({ C, config, cambiar }) {
  const [ahora, setAhora] = useState(horaLocal());
  const [hh, setHh] = useState(0);
  const [mm, setMm] = useState(0);
  const [txt, setTxt] = useState('');
  useEffect(() => { const t = setInterval(() => setAhora(horaLocal()), 1000); return () => clearInterval(t); }, []);

  const cuenta = (objetivo) => { tocar(); cambiar({ esc: 6, rm: 1, cd: objetivo, hora: horaLocal() }); };
  const medianoche = Math.floor(ahora / 86400) * 86400 + 86400;
  const aLaHora = () => {
    let t = Math.floor(ahora / 86400) * 86400 + hh * 3600 + mm * 60;
    if (t <= ahora) t += 86400;
    cuenta(t);
  };
  const resta = config.cd ? config.cd - ahora : null;
  const fmt = (s) => (s >= 3600 ? `${Math.floor(s / 3600)} h ${dos(Math.floor(s / 60) % 60)} min` : `${Math.floor(s / 60)}:${dos(s % 60)}`);

  return (
    <View>
      <View style={e.fila}>
        {[[0, '🕒 Reloj'], [1, '⏳ Cuenta regresiva']].map(([id, n]) => (
          <TouchableOpacity key={id} style={[e.chip, { borderColor: config.rm === id ? C.acento : C.borde, backgroundColor: config.rm === id ? '#2A0F22' : 'transparent' }]}
            onPress={() => { tocar(); cambiar({ esc: 6, rm: id, hora: horaLocal() }); }}>
            <Text style={{ color: config.rm === id ? C.texto : C.suave, fontWeight: '700' }}>{n}</Text>
          </TouchableOpacity>
        ))}
      </View>

      {config.rm === 0 && <Text style={[e.grande, { color: C.texto }]}>{dos(Math.floor(ahora / 3600) % 24)}:{dos(Math.floor(ahora / 60) % 60)}</Text>}

      {config.rm === 1 && (
        <>
          <Text style={[e.grande, { color: resta > 0 ? C.texto : C.verde }]}>
            {resta === null ? '--' : resta > 0 ? fmt(resta) : '¡Llegó!'}
          </Text>
          <Text style={[e.sub, { color: C.suave }]}>Empezar cuenta</Text>
          <View style={e.chips}>
            <TouchableOpacity style={[e.chipW, { borderColor: C.acento }]} onPress={() => cuenta(medianoche)}><Text style={{ color: C.texto, fontWeight: '700' }}>🎆 Medianoche</Text></TouchableOpacity>
            {[[60, '1 min'], [300, '5 min'], [900, '15 min'], [1800, '30 min'], [3600, '1 h']].map(([s, n]) => (
              <TouchableOpacity key={s} style={[e.chipW, { borderColor: C.borde }]} onPress={() => cuenta(ahora + s)}><Text style={{ color: C.suave, fontWeight: '600' }}>{n}</Text></TouchableOpacity>
            ))}
          </View>
          <Text style={[e.sub, { color: C.suave }]}>O a una hora exacta</Text>
          <View style={[e.fila, { alignItems: 'center' }]}>
            <Paso C={C} valor={hh} max={23} onCambio={setHh} />
            <Text style={[e.dosPuntos, { color: C.texto }]}>:</Text>
            <Paso C={C} valor={mm} max={59} paso={5} onCambio={setMm} />
            <TouchableOpacity style={[e.ir, { backgroundColor: C.acento }]} onPress={aLaHora}><Text style={{ color: '#fff', fontWeight: '800' }}>Poner</Text></TouchableOpacity>
          </View>
          <Text style={[e.sub, { color: C.suave }]}>Al llegar a cero muestra (con fuegos artificiales)</Text>
          <View style={e.fila}>
            <TextInput style={[e.entrada, { borderColor: C.borde, color: C.texto }]} value={txt} onChangeText={setTxt} maxLength={20}
              placeholder={(config.ctx || 'FELIZ 2027').replace(/\^/g, 'Ñ')} placeholderTextColor={C.suave} autoCapitalize="characters" />
            <TouchableOpacity style={[e.ir, { backgroundColor: C.acento }]} onPress={() => { const t = normalizarTexto(txt).slice(0, 20); if (t) { tocar(); cambiar({ ctx: t }); setTxt(''); } }}>
              <Text style={{ color: '#fff', fontWeight: '800' }}>OK</Text>
            </TouchableOpacity>
          </View>
        </>
      )}
    </View>
  );
}

function Paso({ C, valor, max, paso = 1, onCambio }) {
  return (
    <View style={[e.paso, { borderColor: C.borde }]}>
      <TouchableOpacity style={e.pasoBtn} onPress={() => onCambio((valor - paso + max + 1) % (max + 1))}><Text style={{ color: C.texto, fontSize: 18 }}>−</Text></TouchableOpacity>
      <Text style={{ color: C.texto, fontSize: 22, fontWeight: '700', width: 36, textAlign: 'center', fontVariant: ['tabular-nums'] }}>{dos(valor)}</Text>
      <TouchableOpacity style={e.pasoBtn} onPress={() => onCambio((valor + paso) % (max + 1))}><Text style={{ color: C.texto, fontSize: 18 }}>＋</Text></TouchableOpacity>
    </View>
  );
}

const e = StyleSheet.create({
  fila: { flexDirection: 'row', gap: 8, marginTop: 8 },
  chip: { flex: 1, borderWidth: 1, borderRadius: 14, paddingVertical: 12, alignItems: 'center' },
  grande: { fontSize: 44, fontWeight: '800', textAlign: 'center', marginVertical: 12, fontVariant: ['tabular-nums'] },
  sub: { fontSize: 14, marginTop: 12, fontWeight: '600' },
  chips: { flexDirection: 'row', flexWrap: 'wrap', gap: 6, marginTop: 8 },
  chipW: { borderWidth: 1, borderRadius: 18, paddingHorizontal: 12, paddingVertical: 9 },
  dosPuntos: { fontSize: 24, fontWeight: '800' },
  paso: { flexDirection: 'row', alignItems: 'center', borderWidth: 1, borderRadius: 12 },
  pasoBtn: { width: 34, height: 44, alignItems: 'center', justifyContent: 'center' },
  ir: { borderRadius: 12, paddingHorizontal: 16, justifyContent: 'center', height: 44, marginLeft: 'auto' },
  entrada: { flex: 1, borderWidth: 1, borderRadius: 12, paddingHorizontal: 10, height: 44, fontSize: 15, backgroundColor: '#0B0B14' },
});
