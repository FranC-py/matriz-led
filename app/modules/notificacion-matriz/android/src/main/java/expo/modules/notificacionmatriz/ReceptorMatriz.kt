package expo.modules.notificacionmatriz

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent

// Recibe los toques de los botones de la notificación y se los pasa a la app
class ReceptorMatriz : BroadcastReceiver() {
  override fun onReceive(context: Context, intent: Intent) {
    val accion = intent.getStringExtra("accion") ?: return
    if (accion == "cerrar") {
      context.stopService(Intent(context, ServicioMatriz::class.java))
    }
    ServicioMatriz.alAccion?.invoke(accion)
  }
}
