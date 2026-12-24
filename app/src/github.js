// Busca en GitHub Releases la última versión de un archivo (firmware.bin o MatrizLED.apk)
export const REPO = 'FranC-py/matriz-led';

export const esMasNueva = (remota, actual) => {
  if (!remota) return false;
  if (!actual || actual === '--') return true;
  const a = String(remota).replace(/^\D*/, '').split('.').map((n) => parseInt(n, 10) || 0);
  const b = String(actual).replace(/^\D*/, '').split('.').map((n) => parseInt(n, 10) || 0);
  for (let i = 0; i < Math.max(a.length, b.length); i++) {
    if ((a[i] || 0) > (b[i] || 0)) return true;
    if ((a[i] || 0) < (b[i] || 0)) return false;
  }
  return false;
};

// prefijo: 'v' para el firmware, 'app-v' para la app
export const buscarUltima = async (prefijo, archivo) => {
  const r = await fetch(`https://api.github.com/repos/${REPO}/releases?per_page=50`, {
    headers: { Accept: 'application/vnd.github+json' },
  });
  if (r.status === 404) return null;
  if (!r.ok) throw new Error(`GitHub respondió ${r.status}`);
  const lista = await r.json();
  let mejor = null;
  for (const rel of lista) {
    const tag = rel.tag_name || '';
    if (!tag.startsWith(prefijo) || (prefijo === 'v' && tag.startsWith('app-'))) continue;
    const asset = (rel.assets || []).find((a) => a.name === archivo);
    if (!asset) continue;
    const version = tag.slice(prefijo.length);
    if (!mejor || esMasNueva(version, mejor.version)) {
      const z = archivo === 'firmware.bin' ? (rel.assets || []).find((a) => a.name === 'firmware.z') : null;
      mejor = { version, url: asset.browser_download_url, tamano: asset.size, notas: (rel.body || '').trim(), urlZ: z ? z.browser_download_url : null, tamanoZ: z ? z.size : 0 };
    }
  }
  return mejor;
};
