package expo.modules.notificacionmatriz

import android.content.Intent
import android.os.Build
import android.os.Handler
import android.os.Looper
import expo.modules.kotlin.modules.Module
import expo.modules.kotlin.modules.ModuleDefinition

// Puente con JS: mostrar / actualizar / ocultar la notificación, y avisar qué botón se tocó
class NotificacionMatrizModule : Module() {
  // Pulso cada X ms desde Android: con la app de fondo los timers de JS se frenan, esto no
  private val manejador = Handler(Looper.getMainLooper())
  private var cadaMs = 0L
  private val pulso = object : Runnable {
    override fun run() {
      if (cadaMs <= 0) return
      sendEvent("onLatido", mapOf<String, Any>())
      manejador.postDelayed(this, cadaMs)
    }
  }

  override fun definition() = ModuleDefinition {
    Name("NotificacionMatriz")
    Events("onAccion", "onLatido")

    OnCreate {
      ServicioMatriz.alAccion = { accion -> sendEvent("onAccion", mapOf("accion" to accion)) }
    }
    OnDestroy {
      ServicioMatriz.alAccion = null
      cadaMs = 0
      manejador.removeCallbacks(pulso)
    }

    Function("latido") { ms: Int ->
      manejador.removeCallbacks(pulso)
      cadaMs = ms.toLong()
      if (cadaMs > 0) manejador.postDelayed(pulso, cadaMs)
      Unit
    }

    Function("mostrar") { titulo: String, texto: String, prendida: Boolean ->
      val ctx = appContext.reactContext ?: return@Function false
      ServicioMatriz.titulo = titulo
      ServicioMatriz.texto = texto
      ServicioMatriz.prendida = prendida
      if (ServicioMatriz.activo) {
        ServicioMatriz.actualizar(ctx)
        return@Function true
      }
      try {
        val i = Intent(ctx, ServicioMatriz::class.java)
        if (Build.VERSION.SDK_INT >= 26) ctx.startForegroundService(i) else ctx.startService(i)
        true
      } catch (e: Exception) {
        false   // Android no deja arrancarlo desde el fondo: se reintenta cuando la app vuelve adelante
      }
    }

    Function("ocultar") {
      appContext.reactContext?.let { it.stopService(Intent(it, ServicioMatriz::class.java)) }
      Unit
    }
  }
}
