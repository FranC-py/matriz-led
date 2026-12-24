// Ajustes guardados en el celular: escenas favoritas y capacidad del power bank
import { File, Paths } from 'expo-file-system';

const archivo = () => new File(Paths.document, 'ajustes.json');
const PREDETERMINADO = { escenas: [], powerbankMah: 10000 };

export const cargarAjustes = async () => {
  try {
    const f = archivo();
    if (!f.exists) return { ...PREDETERMINADO };
    return { ...PREDETERMINADO, ...JSON.parse(await f.text()) };
  } catch (e) {
    return { ...PREDETERMINADO };
  }
};

export const guardarAjustes = (ajustes) => {
  try {
    const f = archivo();
    if (!f.exists) f.create();
    f.write(JSON.stringify(ajustes));
  } catch (e) {}
};
