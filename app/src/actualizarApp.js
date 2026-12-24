// Actualización de la propia app: baja el APK de GitHub Releases (tags app-vX.Y.Z) mostrando el progreso,
// lo guarda en la carpeta de la app y abre el instalador de Android (hay que tocar "Actualizar").
import { File, Paths } from 'expo-file-system';
import * as IntentLauncher from 'expo-intent-launcher';
import { buscarUltima, esMasNueva } from './github';
import { VERSION_APP } from './version';

export { VERSION_APP };

let xhrActual = null;

export const buscarActualizacionApp = async () => {
  const info = await buscarUltima('app-v', 'MatrizLED.apk');
  if (!info) return { hay: false };
  return { hay: esMasNueva(info.version, VERSION_APP), ...info };
};

// Descarga a memoria con progreso (alProgreso(bajado, total) en bytes)
const descargar = (url, tamano, alProgreso) =>
  new Promise((resolve, reject) => {
    const x = new XMLHttpRequest();
    xhrActual = x;
    x.open('GET', url);
    x.responseType = 'arraybuffer';
    x.timeout = 10 * 60 * 1000;
    x.onprogress = (e) => alProgreso(e.loaded, e.total || tamano || 0);
    x.onload = () => {
      xhrActual = null;
      if (x.status < 200 || x.status >= 300) return reject(new Error(`No se pudo descargar (HTTP ${x.status})`));
      resolve(new Uint8Array(x.response));
    };
    x.onerror = () => { xhrActual = null; reject(new Error('Sin conexión a internet')); };
    x.ontimeout = () => { xhrActual = null; reject(new Error('La descarga tardó demasiado')); };
    x.onabort = () => { xhrActual = null; reject(new Error('Descarga cancelada')); };
    x.send();
  });

// Android no deja instalar si queda menos de ~500 MB libres (el instalador lo reporta como
// "error al analizar el paquete"), así que se revisa antes de bajar nada.
const MB = 1024 * 1024;
const LIBRE_MINIMO = 700 * MB;

export const borrarApkViejo = () => {
  try { const f = new File(Paths.document, 'MatrizLED.apk'); if (f.exists) f.delete(); } catch (e) {}
};

export const instalarActualizacionApp = async (url, tamano, alProgreso) => {
  borrarApkViejo();
  let libre = null;
  try { libre = Paths.availableDiskSpace; } catch (e) {}
  if (typeof libre === 'number' && libre > 0 && libre < LIBRE_MINIMO + (tamano || 30 * MB) * 2) {
    throw new Error(`El celular tiene solo ${Math.round(libre / MB)} MB libres. Android necesita al menos ~${Math.round((LIBRE_MINIMO + (tamano || 30 * MB) * 2) / MB)} MB para actualizar: borrá fotos, videos o apps y probá de nuevo.`);
  }
  const bytes = await descargar(url, tamano, alProgreso);
  if (bytes.byteLength < 1000000 || bytes[0] !== 0x50 || bytes[1] !== 0x4b) {
    throw new Error('El archivo descargado no es una app válida');
  }
  // Se guarda en la carpeta permanente de la app y se verifica el tamaño
  const apk = new File(Paths.document, 'MatrizLED.apk');
  if (apk.exists) apk.delete();
  apk.create();
  apk.write(bytes);
  if (!apk.exists || apk.size !== bytes.byteLength) throw new Error('No se pudo guardar el archivo descargado');

  await IntentLauncher.startActivityAsync('android.intent.action.VIEW', {
    data: apk.contentUri,
    flags: 1,   // FLAG_GRANT_READ_URI_PERMISSION
    type: 'application/vnd.android.package-archive',
  });
};

export const cancelarDescargaApp = async () => {
  if (xhrActual) { try { xhrActual.abort(); } catch (e) {} xhrActual = null; }
};
