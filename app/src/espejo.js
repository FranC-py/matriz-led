// Copia de todo lo que la app le manda a la matriz. Sirve para dos cosas:
//  1) el simulador (la mini matriz en pantalla sin conexión) arranca con lo mismo que tiene la matriz;
//  2) lo que cambiaste sin conexión (dibujo, proyecto del editor) se le manda apenas se conecta.
const estado = {
  config: {},          // k -> v (todo lo que se mandó o lo que informó la matriz)
  dibujo: [],          // paquetes de dibujo desde el último cuadro entero ('F')
  proyecto: null,      // paquetes del último proyecto del editor ('J'... 'K')
  dibujoPendiente: false,
  proyectoPendiente: false,
};
const oyentes = new Set();

export const espejo = estado;
export const escucharEspejo = (fn) => { oyentes.add(fn); return () => oyentes.delete(fn); };
const avisar = (ev) => oyentes.forEach((fn) => { try { fn(ev); } catch (e) {} });

// Config que se manda (o que informa la matriz al conectarse: desdeMatriz = true no se reenvía)
export const anotarConfig = (cambios, desdeMatriz = false) => {
  Object.assign(estado.config, cambios);
  avisar({ config: cambios, desdeMatriz });
};
export const anotarDibujo = (bytes, conectada) => {
  if (bytes[0] === 70 || bytes[0] === 67) estado.dibujo = [bytes];   // 'F' cuadro entero o 'C' borrar: empieza de cero
  else { estado.dibujo.push(bytes); if (estado.dibujo.length > 400) estado.dibujo.splice(1, 100); }
  if (!conectada) estado.dibujoPendiente = true;
  avisar({ paquetes: [bytes] });
};
export const anotarProyecto = (paquetes, conectada) => {
  estado.proyecto = paquetes;
  if (!conectada) estado.proyectoPendiente = true;
  avisar({ paquetes });
};
export const anotarBoton = (b) => avisar({ boton: b });
