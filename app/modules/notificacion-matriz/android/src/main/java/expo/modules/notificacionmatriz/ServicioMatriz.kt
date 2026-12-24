package expo.modules.notificacionmatriz

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import android.widget.RemoteViews

// Servicio en primer plano: mantiene viva la conexión Bluetooth con la app de fondo
// y muestra la notificación fija con los botones.
class ServicioMatriz : Service() {
  companion object {
    const val CANAL = "matriz_control"
    const val ID = 4207
    var alAccion: ((String) -> Unit)? = null
    @Volatile var titulo = "Matriz LED"
    @Volatile var texto = ""
    @Volatile var prendida = true
    @Volatile var activo = false

    private fun crearCanal(ctx: Context) {
      if (Build.VERSION.SDK_INT < 26) return
      val nm = ctx.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
      if (nm.getNotificationChannel(CANAL) != null) return
      val c = NotificationChannel(CANAL, "Control de la matriz", NotificationManager.IMPORTANCE_LOW)
      c.description = "Botones para manejar la matriz sin abrir la app"
      c.setShowBadge(false)
      nm.createNotificationChannel(c)
    }

    private fun boton(ctx: Context, accion: String, codigo: Int): PendingIntent {
      val i = Intent(ctx, ReceptorMatriz::class.java).putExtra("accion", accion).setPackage(ctx.packageName)
      return PendingIntent.getBroadcast(ctx, codigo, i, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
    }

    private fun vista(ctx: Context, layout: Int, conTexto: Boolean): RemoteViews {
      val v = RemoteViews(ctx.packageName, layout)
      v.setOnClickPendingIntent(R.id.b_anterior, boton(ctx, "anterior", 1))
      v.setOnClickPendingIntent(R.id.b_onoff, boton(ctx, "onoff", 2))
      v.setOnClickPendingIntent(R.id.b_siguiente, boton(ctx, "siguiente", 3))
      v.setOnClickPendingIntent(R.id.b_menos, boton(ctx, "menos", 4))
      v.setOnClickPendingIntent(R.id.b_mas, boton(ctx, "mas", 5))
      v.setTextViewText(R.id.b_onoff, if (prendida) "💡" else "⚫")
      if (conTexto) {
        v.setTextViewText(R.id.t_titulo, titulo)
        v.setTextViewText(R.id.t_texto, texto)
      }
      return v
    }

    fun construir(ctx: Context): Notification {
      crearCanal(ctx)
      val b = if (Build.VERSION.SDK_INT >= 26) Notification.Builder(ctx, CANAL)
              else @Suppress("DEPRECATION") Notification.Builder(ctx)
      val abrir = ctx.packageManager.getLaunchIntentForPackage(ctx.packageName)
      if (abrir != null) {
        b.setContentIntent(PendingIntent.getActivity(ctx, 0, abrir, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE))
      }
      b.setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
        .setContentTitle(titulo)
        .setContentText(texto)
        .setOngoing(true)
        .setOnlyAlertOnce(true)
        .setShowWhen(false)
        .setStyle(Notification.DecoratedCustomViewStyle())
        .setCustomContentView(vista(ctx, R.layout.notif_matriz_chica, false))
        .setCustomBigContentView(vista(ctx, R.layout.notif_matriz_grande, true))
        .addAction(Notification.Action.Builder(null, "Cerrar", boton(ctx, "cerrar", 6)).build())
      if (Build.VERSION.SDK_INT >= 31) b.setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE)
      return b.build()
    }

    fun actualizar(ctx: Context) {
      val nm = ctx.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
      nm.notify(ID, construir(ctx))
    }
  }

  override fun onBind(intent: Intent?): IBinder? = null

  override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
    val n = construir(this)
    try {
      if (Build.VERSION.SDK_INT >= 29) startForeground(ID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
      else startForeground(ID, n)
      activo = true
    } catch (e: Exception) {
      // Sin permiso de Bluetooth todavía: se intenta de nuevo cuando la app lo pida
      activo = false
      stopSelf()
    }
    return START_NOT_STICKY
  }

  override fun onDestroy() {
    activo = false
    super.onDestroy()
  }

  override fun onTaskRemoved(rootIntent: Intent?) {
    // Cerraste la app desde recientes: se va la notificación también
    activo = false
    stopSelf()
  }
}
