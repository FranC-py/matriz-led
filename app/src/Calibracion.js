// Calibración de corriente: la matriz muestra patrones fijos (uno por vez, avanzás vos) y anotás
// lo que marca la fuente. Con eso se arma la fórmula real para el limitador de corriente.
import React, { useEffect, useState } from 'react';
import { View, Text, Modal, TouchableOpacity, TextInput, StyleSheet, ScrollView, Share, Vibration, StatusBar } from 'react-native';
import { enviarConfig } from './ble';

// Igual que PATRONES_CAL en main.cpp. "peor" = peor caso de datasheet (20 mA por color a 255)
export const PATRONES = [
  ['Todo negro', 'Consumo base (los 300 chips igual consumen)', 0.3],
  ['10 LEDs rojos al 100%', 'Solo el rojo', 0.2],
  ['10 LEDs verdes al 100%', 'Solo el verde', 0.2],
  ['10 LEDs azules al 100%', 'Solo el azul', 0.2],
  ['10 LEDs blancos al 100%', 'Los tres colores juntos', 0.6],
  ['20 LEDs blancos al 100%', 'Si crece parejo con la cantidad', 1.2],
  ['20 LEDs blancos al 50%', 'Si es lineal con el brillo', 0.6],
  ['300 LEDs blancos al 3%', 'Pantalla entera, muy poco brillo', 0.55],
  ['300 LEDs blancos al 6%', 'Pantalla entera, un poco más', 1.1],
  ['300 LEDs rojos al 15%', 'Un color en toda la pantalla', 0.9],
  ['150 LEDs blancos al 10%', 'Media pantalla', 0.9],
  ['Arcoíris quieto al 6%', 'Un caso con colores mezclados', 1.1],
];

const C = { fondo: '#07070D', sup: '#111119', sup2: '#191924', borde: '#24243A', texto: '#F4F4FA', suave: '#8D8DA6', acento: '#FF2D95', acento2: '#22D3EE', verde: '#4ADE80', amarillo: '#FDE047' };
const tocar = () => { try { Vibration.vibrate(12); } catch (e) {} };

export default function Calibracion({ visible, onCerrar, medidas = {}, onMedidas }) {
  const [n, setN] = useState(1);
  const [txt, setTxt] = useState('');

  // Mientras está abierta: mostrar el patrón n (se renueva cada 20 s; si se corta, la placa vuelve sola en 1 min)
  useEffect(() => {
    if (!visible) return undefined;
    enviarConfig({ cal: n });
    const t = setInterval(() => enviarConfig({ cal: n }), 20000);
    return () => clearInterval(t);
  }, [visible, n]);
  useEffect(() => { if (!visible) enviarConfig({ cal: 0 }); }, [visible]);
  useEffect(() => { setTxt(medidas[n] != null ? String(medidas[n]) : ''); }, [n, visible]); // eslint-disable-line

  const guardar = (v) => {
    setTxt(v);
    const num = parseFloat(v.replace(',', '.'));
    const m = { ...medidas };
    if (num >= 0) m[n] = num; else delete m[n];
    onMedidas(m);
  };
  const ir = (d) => { tocar(); setN((x) => Math.min(PATRONES.length, Math.max(1, x + d))); };
  const [nom, para, peor] = PATRONES[n - 1];
  const hechas = Object.keys(medidas).length;
  const resumen = () => PATRONES.map(([no], i) => `${i + 1}. ${no}: ${medidas[i + 1] != null ? `${medidas[i + 1]} A` : '—'}`).join('\n');

  return (
    <Modal visible={visible} animationType="slide" onRequestClose={onCerrar} statusBarTranslucent>
      <View style={[e.raiz, { paddingTop: (StatusBar.currentHeight || 24) + 10 }]}>
        <View style={e.fila}>
          <Text style={e.titulo}>⚡ Calibrar corriente</Text>
          <TouchableOpacity onPress={onCerrar} style={e.cerrar}><Text style={{ color: C.texto, fontSize: 18, fontWeight: '800' }}>✕</Text></TouchableOpacity>
        </View>
        <Text style={e.ayuda}>Alimentá la matriz con la fuente de laboratorio a 5 V. En cada patrón esperá unos segundos a que se estabilice, anotá la corriente y pasá al siguiente. Nada avanza solo.</Text>

        <View style={e.tarjeta}>
          <Text style={e.num}>Patrón {n} de {PATRONES.length}</Text>
          <Text style={e.nombre}>{nom}</Text>
          <Text style={e.para}>{para} · peor caso ≈ {String(peor).replace('.', ',')} A</Text>
          <Text style={[e.etq, { marginTop: 16 }]}>LO QUE MARCA LA FUENTE</Text>
          <View style={e.fila}>
            <TextInput value={txt} onChangeText={(v) => guardar(v.replace(/[^0-9.,]/g, ''))} keyboardType="decimal-pad" placeholder="0,00"
              placeholderTextColor={C.suave} style={e.entrada} maxLength={6} />
            <Text style={{ color: C.texto, fontSize: 26, fontWeight: '900', marginLeft: 10 }}>A</Text>
          </View>
        </View>

        <View style={[e.fila, { marginTop: 14, gap: 10 }]}>
          <TouchableOpacity disabled={n <= 1} onPress={() => ir(-1)} style={[e.boton, { opacity: n <= 1 ? 0.35 : 1 }]}><Text style={e.botonTxt}>◀ Anterior</Text></TouchableOpacity>
          <TouchableOpacity disabled={n >= PATRONES.length} onPress={() => ir(1)} style={[e.boton, e.botonPpal, { opacity: n >= PATRONES.length ? 0.35 : 1 }]}><Text style={[e.botonTxt, { color: '#fff' }]}>Siguiente ▶</Text></TouchableOpacity>
        </View>

        <ScrollView style={{ flex: 1, marginTop: 14 }} contentContainerStyle={{ paddingBottom: 40 }}>
          {PATRONES.map(([no], i) => (
            <TouchableOpacity key={i} onPress={() => { tocar(); setN(i + 1); }} style={[e.item, n === i + 1 && { borderColor: C.acento }]}>
              <Text style={{ color: C.suave, width: 26, fontWeight: '800' }}>{i + 1}</Text>
              <Text style={{ color: C.texto, flex: 1 }} numberOfLines={1}>{no}</Text>
              <Text style={{ color: medidas[i + 1] != null ? C.verde : C.suave, fontWeight: '800' }}>{medidas[i + 1] != null ? `${String(medidas[i + 1]).replace('.', ',')} A` : '—'}</Text>
            </TouchableOpacity>
          ))}
          <TouchableOpacity onPress={() => Share.share({ message: `Medidas de corriente (matriz LED)\n${resumen()}` })} style={[e.boton, { marginTop: 12 }]}>
            <Text style={e.botonTxt}>📤 Compartir las medidas ({hechas}/{PATRONES.length})</Text>
          </TouchableOpacity>
        </ScrollView>
      </View>
    </Modal>
  );
}

const e = StyleSheet.create({
  raiz: { flex: 1, backgroundColor: C.fondo, paddingHorizontal: 16 },
  fila: { flexDirection: 'row', alignItems: 'center' },
  titulo: { color: C.texto, fontSize: 22, fontWeight: '900', flex: 1 },
  cerrar: { width: 42, height: 42, borderRadius: 14, borderWidth: 1, borderColor: C.borde, alignItems: 'center', justifyContent: 'center', backgroundColor: C.sup },
  ayuda: { color: C.suave, marginTop: 8, fontSize: 13 },
  tarjeta: { backgroundColor: C.sup, borderRadius: 22, borderWidth: 1, borderColor: C.borde, padding: 16, marginTop: 14 },
  num: { color: C.acento2, fontWeight: '900', fontSize: 12, letterSpacing: 1 },
  nombre: { color: C.texto, fontSize: 24, fontWeight: '900', marginTop: 4 },
  para: { color: C.suave, marginTop: 4 },
  etq: { color: C.suave, fontSize: 11, fontWeight: '900', letterSpacing: 0.9 },
  entrada: { flex: 1, height: 58, borderRadius: 16, borderWidth: 1, borderColor: C.acento, backgroundColor: '#0B0B14', color: C.texto, fontSize: 28, fontWeight: '900', paddingHorizontal: 14, marginTop: 6 },
  boton: { flex: 1, height: 54, borderRadius: 16, borderWidth: 1, borderColor: C.borde, backgroundColor: C.sup2, alignItems: 'center', justifyContent: 'center' },
  botonPpal: { backgroundColor: C.acento, borderColor: C.acento },
  botonTxt: { color: C.texto, fontWeight: '900', fontSize: 16 },
  item: { flexDirection: 'row', alignItems: 'center', borderWidth: 1, borderColor: C.borde, borderRadius: 14, padding: 12, marginBottom: 6, backgroundColor: C.sup },
});
