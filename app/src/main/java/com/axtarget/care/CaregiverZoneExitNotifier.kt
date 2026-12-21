package com.axtarget.care

import android.Manifest
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat

/** Local alert on the caregiver device when the linked person leaves a shared safe zone. */
object CaregiverZoneExitNotifier {
    private const val CHANNEL_ID = "caregiver_zone_exit"
    private const val NOTIFICATION_TAG = "caregiver_zone_exit"

    fun show(context: Context, person: String, zone: String, dedupeId: String) {
        if (Build.VERSION.SDK_INT >= 33 && context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) return
        val manager = context.getSystemService(NotificationManager::class.java) ?: return
        if (Build.VERSION.SDK_INT >= 26) {
            manager.createNotificationChannel(NotificationChannel(
                CHANNEL_ID,
                "Alertas de zonas seguras",
                NotificationManager.IMPORTANCE_HIGH,
            ).apply { enableVibration(true) })
        }
        val intent = PendingIntent.getActivity(
            context,
            dedupeId.hashCode(),
            Intent(context, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
        NotificationManagerCompat.from(context).notify(NOTIFICATION_TAG, dedupeId.hashCode(), NotificationCompat.Builder(context, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_launcher)
            .setContentTitle("AxTarget Care · salida de zona segura")
            .setContentText("$person salió de $zone.")
            .setCategory(NotificationCompat.CATEGORY_ALARM)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setAutoCancel(true)
            .setContentIntent(intent)
            .build())
    }
}
