// Ícono de encendido dibujado (el carácter ⏻ no existe en muchas fuentes de Android)
import React from 'react';
import { View } from 'react-native';

export default function IconoPower({ color = '#fff', fondo = '#000', tam = 28 }) {
  const grosor = Math.max(2, Math.round(tam / 9));
  return (
    <View style={{ width: tam, height: tam, alignItems: 'center', justifyContent: 'center' }}>
      <View style={{ width: tam * 0.82, height: tam * 0.82, borderRadius: tam, borderWidth: grosor, borderColor: color, marginTop: tam * 0.1 }} />
      {/* hueco arriba del círculo */}
      <View style={{ position: 'absolute', top: 0, width: tam * 0.36, height: tam * 0.42, backgroundColor: fondo }} />
      {/* palito */}
      <View style={{ position: 'absolute', top: 0, width: grosor, height: tam * 0.5, borderRadius: grosor, backgroundColor: color }} />
    </View>
  );
}
