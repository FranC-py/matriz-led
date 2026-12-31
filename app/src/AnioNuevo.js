// 🎆 Año Nuevo: avisos que vos armás ("FALTAN 30 MINUTOS") + lo automático de la matriz:
// a los 30 s toma la pantalla, a los 10 s números gigantes y a las 00:00 fuegos con el texto final.
import React, { useEffect, useRef, useState } from 'react';
import { View, Text, TouchableOpacity, TextInput, StyleSheet, Vibration, Switch } from 'react-native';
import { enviarConfig } from './ble';
import { normalizarTexto } from './panel';

const tocar = () => { try { Vibration.vibrate(10); } catch (e) {} };
export const textoAuto = (m) => (m % 60 === 0 && m >= 60 ? (m === 60 ? 'FALTA 1 HORA' : `FALTAN ${m / 60} HORAS`)
  : m === 1 ? 'FALTA 1 MINUTO' : `FALTAN ${m} MINUTOS`);
export const AVISOS_DEFECTO = [60, 30, 15, 10, 5, 2, 1].map((m) => ({ m, t: textoAuto(m) }));
export const FINAL_DEFECTO = 'FELIZ AÑO NUEVO 2027';
const limpio = (t) => normalizarTexto(t).replace(/[|;]/g, '').slice(0, 30);
const aTextoMatriz = (t) => limpio(t).replace(/\^/g, 'Ñ');

// Lo que se manda a la matriz (entra en un solo mensaje de Bluetooth)
export const configAnioNuevo = (a) => {
  const avisos = [...(a.avisos || AVISOS_DEFECTO)].filter((x) => x.m > 0).sort((x, y) => y.m - x.m).slice(0, 12);
  let nya = avisos.map((x) => `${x.m}:${limpio(x.t || textoAuto(x.m))}`).join('|');
  while (nya.length > 200) nya = nya.slice(0, nya.lastIndexOf('|'));
  return { ny: a.on === false ? 0 : 1, nya, nyf: limpio(a.final || FINAL_DEFECTO) };
};

const falta = (s) => {
  if (s == null) return null;
  if (s <= -999999) return '⚠️ La matriz no sabe la hora. Conectala con la app (aunque sea un ratito) después de prenderla.';
  if (s <= 0) return s > -60 ? '🎆 ¡Feliz año nuevo!' : null;
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), sg = s % 60;
  return `⏳ Faltan ${h ? `${h} h ` : ''}${h || m ? `${m} min` : `${sg} s`} para las 00:00`;
};

export default function AnioNuevo({ C, ajustes, cambiarAjustes, teleRef, conectada }) {
  const a = ajustes.anioNuevo || {};
  const avisos = a.avisos || AVISOS_DEFECTO;
  const [restante, setRestante] = useState(null);
  const [probando, setProbando] = useState(false);
  const tEnviar = useRef(null);

  // Cuánto falta (lo informa la matriz, cada segundo)
  useEffect(() => {
    const iv = setInterval(() => { const t = teleRef && teleRef.current; setRestante(conectada && t && typeof t.nyr === 'number' ? t.nyr : null); }, 1000);
    return () => clearInterval(iv);
  }, [conectada, teleRef]);

  const guardar = (cambios) => {
    const nuevo = { ...a, avisos, ...cambios };
    cambiarAjustes({ anioNuevo: nuevo });
    clearTimeout(tEnviar.current);
    tEnviar.current = setTimeout(() => enviarConfig(configAnioNuevo(nuevo)), 500);
  };
  const cambiarAviso = (i, cm) => guardar({ avisos: avisos.map((x, j) => {
    if (j !== i) return x;
    const n = { ...x, ...cm };
    if (cm.m != null && (x.t === textoAuto(x.m) || !x.t)) n.t = textoAuto(cm.m);   // si el texto era el automático, lo actualiza
    return n;
  }) });
  const probar = () => {
    tocar(); setProbando(true);
    enviarConfig({ ...configAnioNuevo({ ...a, avisos }), nyp: 75 });   // "medianoche" en 75 s: el aviso de 1 min sale a los 15 s
    setTimeout(() => setProbando(false), 140000);
  };
  const cancelar = () => { tocar(); setProbando(false); enviarConfig({ nyp: 0 }); };
  const msg = falta(restante);

  return (
    <View>
      <View style={e.fila}>
        <View style={{ flex: 1 }}>
          <Text style={[e.tit, { color: C.texto }]}>Cuenta de Año Nuevo</Text>
          <Text style={[e.ayuda, { color: C.suave }]}>Funciona sola sobre cualquier cosa que esté mostrando, y a los 30 s se prende aunque la hayas apagado.</Text>
        </View>
        <Switch value={a.on !== false} onValueChange={(v) => { tocar(); guardar({ on: v }); }} trackColor={{ true: C.acento }} />
      </View>
      {!!msg && <Text style={[e.estado, { color: restante <= -999999 ? C.amarillo : C.acento2 }]}>{msg}</Text>}
      {!conectada && <Text style={[e.ayuda, { color: C.suave, marginTop: 6 }]}>Sin conexión: se guarda y se manda al conectar. La prueba la ves en la mini matriz.</Text>}

      <Text style={[e.etq, { color: C.suave }]}>AVISOS (MINUTOS ANTES Y QUÉ DICE)</Text>
      {avisos.map((x, i) => (
        <View key={i} style={[e.aviso, { borderColor: C.borde }]}>
          <TextInput value={String(x.m)} keyboardType="number-pad" maxLength={4} style={[e.min, { color: C.texto, borderColor: C.borde }]}
            onChangeText={(v) => { const n = parseInt(v.replace(/\D/g, ''), 10); cambiarAviso(i, { m: n > 0 ? Math.min(n, 1440) : 0 }); }} />
          <Text style={{ color: C.suave, marginRight: 6 }}>min</Text>
          <TextInput value={aTextoMatriz(x.t || '')} autoCapitalize="characters" maxLength={30} style={[e.txt, { color: C.texto, borderColor: C.borde }]}
            onChangeText={(v) => cambiarAviso(i, { t: v })} placeholder={textoAuto(x.m || 1)} placeholderTextColor={C.suave} />
          <TouchableOpacity onPress={() => { tocar(); guardar({ avisos: avisos.filter((_, j) => j !== i) }); }} style={e.borrar}><Text style={{ color: C.rojo, fontSize: 16 }}>✕</Text></TouchableOpacity>
        </View>
      ))}
      <View style={[e.fila, { gap: 8, marginTop: 8 }]}>
        {avisos.length < 12 && (
          <TouchableOpacity style={[e.btn, { borderColor: C.borde }]} onPress={() => { tocar(); const usados = avisos.map((x) => x.m); let m = 3; while (usados.includes(m)) m++; guardar({ avisos: [...avisos, { m, t: textoAuto(m) }] }); }}>
            <Text style={[e.btnTxt, { color: C.texto }]}>＋ Agregar aviso</Text>
          </TouchableOpacity>
        )}
        <TouchableOpacity style={[e.btn, { borderColor: C.borde }]} onPress={() => { tocar(); guardar({ avisos: AVISOS_DEFECTO }); }}>
          <Text style={[e.btnTxt, { color: C.suave }]}>↺ Los de siempre</Text>
        </TouchableOpacity>
      </View>

      <Text style={[e.etq, { color: C.suave }]}>LO QUE DICE A LAS 00:00</Text>
      <TextInput value={aTextoMatriz(a.final || FINAL_DEFECTO)} autoCapitalize="characters" maxLength={30} onChangeText={(v) => guardar({ final: v })}
        style={[e.final, { color: C.texto, borderColor: C.borde }]} />

      <View style={[e.pasos, { borderColor: C.borde }]}>
        {[['⏱', 'Avisos', 'los de arriba, por encima de lo que se ve'], ['30', 'A los 30 s', '“FALTAN” y los segundos, pantalla completa'], ['10', 'A los 10 s', 'números gigantes con anillos'], ['🎆', '00:00', 'fuegos + tu texto, 1 minuto, y vuelve a lo que estaba']].map(([ic, t, d]) => (
          <View key={t} style={e.paso}><Text style={[e.pasoIc, { color: C.acento }]}>{ic}</Text><Text style={{ color: C.suave, flex: 1 }}><Text style={{ color: C.texto, fontWeight: '800' }}>{t}: </Text>{d}</Text></View>
        ))}
      </View>
      {probando ? (
        <TouchableOpacity style={[e.probar, { backgroundColor: C.sup2, borderColor: C.borde }]} onPress={cancelar}><Text style={[e.btnTxt, { color: C.texto }]}>■ Cortar la prueba</Text></TouchableOpacity>
      ) : (
        <TouchableOpacity style={[e.probar, { backgroundColor: C.acento, borderColor: C.acento }]} onPress={probar}><Text style={[e.btnTxt, { color: '#fff' }]}>▶ Probar ahora (todo en 75 segundos)</Text></TouchableOpacity>
      )}
    </View>
  );
}

const e = StyleSheet.create({
  fila: { flexDirection: 'row', alignItems: 'center' },
  tit: { fontSize: 16, fontWeight: '900' },
  ayuda: { fontSize: 12, marginTop: 2 },
  estado: { fontSize: 15, fontWeight: '800', marginTop: 10 },
  etq: { fontSize: 11, fontWeight: '900', letterSpacing: 0.9, marginTop: 16, marginBottom: 6 },
  aviso: { flexDirection: 'row', alignItems: 'center', borderWidth: 1, borderRadius: 14, padding: 6, marginBottom: 6, backgroundColor: '#0B0B14' },
  min: { width: 56, height: 40, borderWidth: 1, borderRadius: 10, textAlign: 'center', fontSize: 16, fontWeight: '900', marginRight: 6 },
  txt: { flex: 1, height: 40, borderWidth: 1, borderRadius: 10, paddingHorizontal: 10, fontSize: 14, fontWeight: '800' },
  borrar: { width: 34, height: 40, alignItems: 'center', justifyContent: 'center' },
  btn: { borderWidth: 1, borderRadius: 14, paddingHorizontal: 12, paddingVertical: 10, backgroundColor: '#191924' },
  btnTxt: { fontWeight: '900', fontSize: 14 },
  final: { height: 48, borderWidth: 1, borderRadius: 14, paddingHorizontal: 12, fontSize: 17, fontWeight: '900', backgroundColor: '#0B0B14' },
  pasos: { borderWidth: 1, borderRadius: 14, padding: 10, marginTop: 14, gap: 6 },
  paso: { flexDirection: 'row', alignItems: 'center', gap: 8 },
  pasoIc: { width: 28, textAlign: 'center', fontWeight: '900' },
  probar: { borderWidth: 1, borderRadius: 16, paddingVertical: 14, alignItems: 'center', marginTop: 12 },
});
