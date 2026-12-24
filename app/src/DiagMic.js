// Pantalla "¿Qué escucha el micrófono?": espectro en vivo, nivel de cada canal y diagnóstico automático
import React, { useEffect } from 'react';
import { View, Text, Modal, TouchableOpacity, StyleSheet } from 'react-native';
import { enviarConfig } from './ble';

const C = { tarjeta: '#15151E', borde: '#24243A', texto: '#F2F2F7', suave: '#8E8EA0', acento: '#FF2D95', verde: '#30D158', amarillo: '#FFCC00', rojo: '#FF453A' };
const ETIQUETAS = ['63', '125', '190', '250', '310', '440', '560', '750', '940', '1,2k', '1,6k', '2k', '2,6k', '3,3k', '4,3k', '8k'];

// Interpreta los datos crudos y explica qué puede estar mal
export const diagnosticar = (m) => {
  if (!m) return { color: C.suave, titulo: 'Esperando datos de la placa...', detalle: 'Si no aparece nada en unos segundos, actualizá el firmware de la placa (hace falta la 1.3.0 o más nueva).' };
  if (!m.ok) return { color: C.rojo, titulo: 'El micrófono no se pudo iniciar', detalle: 'La XIAO no pudo arrancar el I2S. Reiniciá la placa; si sigue, avisame.' };
  const ceroL = m.zl >= 95, ceroR = m.zr >= 95, unoL = m.ul >= 95, unoR = m.ur >= 95;
  if (ceroL && ceroR) return { color: C.rojo, titulo: 'No llega ningún dato (todo en 0)', detalle: 'El micrófono no está mandando nada. Revisá: VDD a 3V3 (no a 5V) y GND; SD a D8; que SCK (D10) y WS (D9) no estén cruzados; y soldaduras frías. Medí 3,3 V entre VDD y GND del módulo.' };
  if ((unoL || ceroL) && (unoR || ceroR) && (unoL || unoR)) return { color: C.rojo, titulo: 'La línea de datos está pegada', detalle: 'SD queda fija en 1: puede estar en corto con 3V3, al aire, o el micrófono sin alimentación. Revisá la soldadura de SD (D8) y VDD/GND.' };
  const db = Math.max(m.dl, m.dr);
  if (db < -100) return { color: C.amarillo, titulo: 'Llegan datos pero casi en silencio', detalle: 'Hablá o aplaudí cerca. Si no sube, el agujerito del micrófono puede estar tapado (cinta, flux) o el módulo dañado.' };
  const canal = m.ch === 'R' ? 'derecho (el pin L/R está a VDD o al aire; igual funciona)' : 'izquierdo';
  return { color: C.verde, titulo: 'El micrófono funciona', detalle: `Usando el canal ${canal}. Si los efectos no reaccionan, subí la sensibilidad o elegí un modo con 🎤.` };
};

export default function DiagMic({ visible, onCerrar, mic, conectada }) {
  // Mientras la ventana está abierta, le pide a la placa que mande el espectro (se renueva cada 5 s)
  useEffect(() => {
    if (!visible || !conectada) return undefined;
    enviarConfig({ diag: 1 });
    const t = setInterval(() => enviarConfig({ diag: 1 }), 5000);
    return () => { clearInterval(t); enviarConfig({ diag: 0 }); };
  }, [visible, conectada]);

  const d = diagnosticar(mic);
  const bandas = mic?.bandas?.length === 16 ? mic.bandas : Array(16).fill(0);
  const nivel = mic ? Math.max(0, Math.min(100, mic.nv || 0)) : 0;
  const barra = (db) => Math.max(0, Math.min(100, ((db ?? -140) + 120) / 1.2));

  return (
    <Modal visible={visible} transparent animationType="fade" onRequestClose={onCerrar}>
      <View style={e.velo}>
        <View style={e.ventana}>
          <Text style={e.titulo}>¿Qué escucha el micrófono?</Text>

          <View style={e.espectro}>
            {bandas.map((v, i) => (
              <View key={i} style={e.columna}>
                <View style={[e.barraEsp, { height: `${Math.max(2, (v / 110) * 100)}%`, backgroundColor: v > 85 ? C.rojo : v > 60 ? C.amarillo : C.verde }]} />
              </View>
            ))}
          </View>
          <View style={e.etiquetas}>
            {ETIQUETAS.map((t, i) => <Text key={i} style={e.etiqueta}>{i % 3 === 0 || i === 15 ? t : ''}</Text>)}
          </View>
          <Text style={e.ayudaEje}>Hz</Text>

          <Text style={e.subtitulo}>Lo que usan los efectos</Text>
          <View style={e.medidor}><View style={[e.medidorRelleno, { width: `${nivel}%` }]} /></View>

          <Text style={e.subtitulo}>Señal cruda por canal</Text>
          {['L', 'R'].map((ch) => {
            const db = ch === 'L' ? mic?.dl : mic?.dr;
            const ceros = ch === 'L' ? mic?.zl : mic?.zr;
            return (
              <View key={ch} style={e.filaCanal}>
                <Text style={[e.canal, mic?.ch === ch && { color: C.texto }]}>{ch === 'L' ? 'Izq' : 'Der'}{mic?.ch === ch ? ' ●' : ''}</Text>
                <View style={e.medidorChico}><View style={[e.medidorRelleno, { width: `${barra(db)}%`, backgroundColor: C.acento }]} /></View>
                <Text style={e.dato}>{mic ? `${db} dB · ${ceros}% en 0` : '--'}</Text>
              </View>
            );
          })}

          <View style={[e.diag, { borderColor: d.color }]}>
            <Text style={[e.diagTitulo, { color: d.color }]}>{d.titulo}</Text>
            <Text style={e.diagDetalle}>{d.detalle}</Text>
          </View>

          <TouchableOpacity style={e.boton} onPress={onCerrar}><Text style={e.botonTxt}>Cerrar</Text></TouchableOpacity>
        </View>
      </View>
    </Modal>
  );
}

const e = StyleSheet.create({
  velo: { flex: 1, backgroundColor: 'rgba(0,0,0,0.7)', justifyContent: 'center', padding: 16 },
  ventana: { backgroundColor: C.tarjeta, borderRadius: 20, padding: 18, borderWidth: 1, borderColor: C.borde },
  titulo: { color: C.texto, fontSize: 18, fontWeight: '700', marginBottom: 12 },
  espectro: { flexDirection: 'row', height: 150, alignItems: 'flex-end', backgroundColor: '#0B0B14', borderRadius: 12, padding: 6 },
  columna: { flex: 1, height: '100%', justifyContent: 'flex-end', marginHorizontal: 1.5 },
  barraEsp: { borderRadius: 3 },
  etiquetas: { flexDirection: 'row', marginTop: 4 },
  etiqueta: { flex: 1, color: C.suave, fontSize: 9, textAlign: 'center' },
  ayudaEje: { color: C.suave, fontSize: 10, textAlign: 'right' },
  subtitulo: { color: C.suave, fontSize: 13, marginTop: 10, marginBottom: 6 },
  medidor: { height: 12, borderRadius: 6, backgroundColor: C.borde, overflow: 'hidden' },
  medidorChico: { flex: 1, height: 8, borderRadius: 4, backgroundColor: C.borde, overflow: 'hidden', marginHorizontal: 8 },
  medidorRelleno: { height: '100%', backgroundColor: C.verde },
  filaCanal: { flexDirection: 'row', alignItems: 'center', marginBottom: 6 },
  canal: { color: C.suave, width: 44, fontWeight: '600' },
  dato: { color: C.suave, fontSize: 12, width: 120, textAlign: 'right', fontVariant: ['tabular-nums'] },
  diag: { borderWidth: 1, borderRadius: 12, padding: 12, marginTop: 10 },
  diagTitulo: { fontWeight: '700', fontSize: 15 },
  diagDetalle: { color: C.suave, fontSize: 13, marginTop: 4, lineHeight: 18 },
  boton: { borderColor: C.borde, borderWidth: 1, borderRadius: 14, paddingVertical: 12, alignItems: 'center', marginTop: 12 },
  botonTxt: { color: C.texto, fontWeight: '600' },
});
