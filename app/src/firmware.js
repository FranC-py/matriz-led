// Firmware de la placa: última versión publicada en GitHub Releases (tags vX.Y.Z)
import { buscarUltima } from './github';
export { esMasNueva } from './github';

export const buscarUltimaVersion = () => buscarUltima('v', 'firmware.bin');

// Descarga con progreso: alProgreso(bajado, total) en bytes
export const descargarFirmware = (url, alProgreso, tamano) =>
  new Promise((resolve, reject) => {
    const x = new XMLHttpRequest();
    x.open('GET', url);
    x.responseType = 'arraybuffer';
    x.timeout = 120000;
    x.onprogress = (e) => alProgreso && alProgreso(e.loaded, e.total || tamano || 0);
    x.onload = () => {
      if (x.status < 200 || x.status >= 300) return reject(new Error(`No se pudo descargar (HTTP ${x.status})`));
      const bytes = new Uint8Array(x.response);
      if (!bytes.byteLength) return reject(new Error('El archivo descargado está vacío'));
      resolve(bytes);
    };
    x.onerror = () => reject(new Error('Sin conexión a internet'));
    x.ontimeout = () => reject(new Error('La descarga tardó demasiado'));
    x.send();
  });
