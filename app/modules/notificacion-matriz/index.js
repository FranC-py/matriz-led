// Notificación fija con botones para manejar la matriz sin abrir la app (módulo nativo propio)
import { requireOptionalNativeModule } from 'expo';

const nativo = requireOptionalNativeModule('NotificacionMatriz');

export const hayNotificacion = !!nativo;
export const mostrarNotificacion = (titulo, texto, prendida) => { try { return nativo?.mostrar(titulo, texto, !!prendida); } catch (e) { return false; } };
export const ocultarNotificacion = () => { try { nativo?.ocultar(); } catch (e) {} };
export const escucharNotificacion = (fn) => {
  if (!nativo) return () => {};
  const s = nativo.addListener('onAccion', (ev) => fn(ev?.accion));
  return () => s.remove();
};

// Pulso nativo (sigue con la app de fondo)
export const escucharLatido = (fn, ms = 1000) => {
  if (!nativo) return () => {};
  const s = nativo.addListener('onLatido', fn);
  try { nativo.latido(ms); } catch (e) {}
  return () => { s.remove(); try { nativo.latido(0); } catch (e) {} };
};
