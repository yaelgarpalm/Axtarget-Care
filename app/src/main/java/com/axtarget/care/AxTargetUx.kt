package com.axtarget.care

/**
 * Product rules that are independent from Android views.
 *
 * Keeping role navigation and status wording in one place avoids the old screen-by-screen
 * drift where the same link, device or sync state was described in different ways.
 */
object AxTargetTabs {
    const val HOME = 0
    const val ACTIVITY = 1
    const val CONTACTS = 2
    const val SETTINGS = 3
    const val PROFILE = 4
    const val CAMERA = 5
    const val ROLE = 6
    const val DEVICE = 7
    const val MEDICATIONS = 8
    const val CARE = 9
    const val SUPERVISION = 10
    const val MEDICATION_RECORDS = 11
    const val PULSE = 12
    const val OXYGEN = 13
    const val ALERT_HISTORY = 14
    const val ALERT_DETAILS = 15
    const val HELP_REQUEST = 16
    const val ALERT_PRACTICE = 17
    const val BRACELET_ALERT = 18
    const val BRACELET_PAIR = 19
    const val BRACELET_DIAGNOSTIC = 20
    const val SAFE_ZONES = 21
    const val ADD_CONTACT = 22
    const val EMERGENCY_CARD = 23
    const val REPORT = 24
    const val CARE_SETTINGS = 26
}

enum class AxTargetRole { WEARER, CAREGIVER, CAMERA }

enum class AxTargetNavKey { HOME, ACTIVITY, CONTACTS, MEDICATIONS, SETTINGS, CAMERA, EVENTS, LINK, SUPERVISION }

data class AxTargetNavItem(
    val key: AxTargetNavKey,
    val label: String,
    val iconRes: Int,
    val targetTab: Int,
)

data class AxTargetCopy(val title: String, val detail: String, val tone: AxTargetTone)

enum class AxTargetTone { POSITIVE, INFO, WARNING, CRITICAL, NEUTRAL }

object AxTargetNavigationPolicy {
    fun role(raw: String): AxTargetRole = when (raw) {
        AppStore.ROLE_CAREGIVER -> AxTargetRole.CAREGIVER
        AppStore.ROLE_CAMERA -> AxTargetRole.CAMERA
        else -> AxTargetRole.WEARER
    }

    /**
     * Four primary destinations per account type, exactly as the redesigned bottom navigation
     * (Inicio, Alertas, Salud, Supervisión). Ajustes is a secondary screen reached from the
     * profile, like the mockups' top-right person button.
     */
    fun items(role: AxTargetRole): List<AxTargetNavItem> = when (role) {
        AxTargetRole.CAREGIVER -> listOf(
            AxTargetNavItem(AxTargetNavKey.HOME, "Inicio", R.drawable.v5_home, AxTargetTabs.HOME),
            AxTargetNavItem(AxTargetNavKey.ACTIVITY, "Alertas", R.drawable.v5_bell, AxTargetTabs.ACTIVITY),
            AxTargetNavItem(AxTargetNavKey.MEDICATIONS, "Salud", R.drawable.v5_pulse, AxTargetTabs.MEDICATIONS),
            AxTargetNavItem(AxTargetNavKey.SUPERVISION, "Supervisión", R.drawable.v5_supervision, AxTargetTabs.SUPERVISION),
        )
        AxTargetRole.CAMERA -> listOf(
            AxTargetNavItem(AxTargetNavKey.CAMERA, "Inicio", R.drawable.v5_home, AxTargetTabs.HOME),
            AxTargetNavItem(AxTargetNavKey.EVENTS, "Alertas", R.drawable.v5_bell, AxTargetTabs.ACTIVITY),
            AxTargetNavItem(AxTargetNavKey.LINK, "Vincular", R.drawable.v5_link, AxTargetTabs.CONTACTS),
            AxTargetNavItem(AxTargetNavKey.SETTINGS, "Ajustes", R.drawable.v5_settings, AxTargetTabs.SETTINGS),
        )
        AxTargetRole.WEARER -> listOf(
            AxTargetNavItem(AxTargetNavKey.HOME, "Inicio", R.drawable.v5_home, AxTargetTabs.HOME),
            AxTargetNavItem(AxTargetNavKey.ACTIVITY, "Alertas", R.drawable.v5_bell, AxTargetTabs.ACTIVITY),
            AxTargetNavItem(AxTargetNavKey.MEDICATIONS, "Salud", R.drawable.v5_pulse, AxTargetTabs.MEDICATIONS),
            AxTargetNavItem(AxTargetNavKey.SUPERVISION, "Supervisión", R.drawable.v5_supervision, AxTargetTabs.SUPERVISION),
        )
    }

    /** The highlighted primary destination, or -1 for a secondary screen opened from one of them. */
    fun selectedIndex(role: AxTargetRole, tab: Int): Int = when (tab) {
        AxTargetTabs.HOME -> 0
        AxTargetTabs.ACTIVITY -> 1
        AxTargetTabs.MEDICATIONS -> 2
        AxTargetTabs.SUPERVISION -> 3
        AxTargetTabs.SETTINGS -> if (role == AxTargetRole.CAMERA) 3 else -1
        AxTargetTabs.CONTACTS -> if (role == AxTargetRole.CAMERA) 2 else -1
        AxTargetTabs.CAMERA -> if (role == AxTargetRole.CAMERA) 0 else -1
        else -> -1
    }

    fun screenName(role: AxTargetRole, tab: Int): String = when (tab) {
        AxTargetTabs.HOME -> when (role) {
            AxTargetRole.CAREGIVER -> "Inicio"
            AxTargetRole.CAMERA -> "Cámara"
            AxTargetRole.WEARER -> "Inicio"
        }
        AxTargetTabs.ACTIVITY -> when (role) {
            AxTargetRole.CAREGIVER -> "Alertas y actividad"
            AxTargetRole.CAMERA -> "Eventos de cámara"
            AxTargetRole.WEARER -> "Alertas"
        }
        AxTargetTabs.CONTACTS -> when (role) {
            AxTargetRole.CAREGIVER -> "Persona vinculada"
            AxTargetRole.CAMERA -> "Vincular cámara"
            AxTargetRole.WEARER -> "Contactos"
        }
        AxTargetTabs.SETTINGS -> "Ajustes"
        AxTargetTabs.PROFILE -> "Mi perfil"
        AxTargetTabs.CAMERA -> "Cámara"
        AxTargetTabs.DEVICE -> "Dispositivos"
        AxTargetTabs.MEDICATIONS -> "Salud"
        AxTargetTabs.CARE -> "Cuidados y rutinas"
        AxTargetTabs.SUPERVISION -> "Supervisión"
        AxTargetTabs.ROLE -> "Modo de este teléfono"
        AxTargetTabs.MEDICATION_RECORDS -> "Medicamentos"
        AxTargetTabs.PULSE -> "Frecuencia cardíaca"
        AxTargetTabs.OXYGEN -> "Oxígeno en sangre"
        AxTargetTabs.ALERT_HISTORY -> "Historial de alertas"
        AxTargetTabs.ALERT_DETAILS -> "Detalle de la alerta"
        AxTargetTabs.HELP_REQUEST -> "Solicitud de ayuda"
        AxTargetTabs.ALERT_PRACTICE -> "Simulacro SOS"
        AxTargetTabs.BRACELET_ALERT -> "Pulsera desconectada"
        AxTargetTabs.BRACELET_PAIR -> "Vincular pulsera"
        AxTargetTabs.BRACELET_DIAGNOSTIC -> "Diagnóstico de pulsera"
        AxTargetTabs.SAFE_ZONES -> "Zonas seguras"
        AxTargetTabs.ADD_CONTACT -> "Añadir contacto"
        AxTargetTabs.EMERGENCY_CARD -> "Ficha de emergencia"
        AxTargetTabs.REPORT -> "Preparar reporte"
        AxTargetTabs.CARE_SETTINGS -> "Ajustes de cuidados"
        else -> "Inicio"
    }

    fun roleLabel(role: AxTargetRole): String = when (role) {
        AxTargetRole.WEARER -> "Persona protegida"
        AxTargetRole.CAREGIVER -> "Cuidador o familiar"
        AxTargetRole.CAMERA -> "Cámara independiente"
    }
}

/** Small account-local screen history for secondary destinations and system/back-button parity. */
class AxTargetNavigationHistory {
    private val previousTabs = mutableListOf<Int>()

    fun record(from: Int, to: Int, destinationIsSecondary: Boolean) {
        if (from == to) return
        if (!destinationIsSecondary) {
            previousTabs.clear()
            return
        }
        previousTabs += from
        if (previousTabs.size > MAX_DEPTH) previousTabs.removeAt(0)
    }

    fun back(): Int? = if (previousTabs.isEmpty()) null else previousTabs.removeAt(previousTabs.lastIndex)
    fun peek(): Int? = previousTabs.lastOrNull()
    fun clear() = previousTabs.clear()
    fun snapshot(): IntArray = previousTabs.toIntArray()

    fun restore(tabs: IntArray?) {
        previousTabs.clear()
        (tabs ?: intArrayOf()).takeLast(MAX_DEPTH).filter { it in 0..AxTargetTabs.CARE_SETTINGS }.forEach { previousTabs.add(it) }
    }

    private companion object { const val MAX_DEPTH = 32 }
}

object AxTargetText {
    fun count(value: Int, singular: String, plural: String = "${singular}s"): String {
        val safe = value.coerceAtLeast(0)
        return "$safe ${if (safe == 1) singular else plural}"
    }
}

object AxTargetStatusCopy {
    fun monitoring(active: Boolean): AxTargetCopy = if (active) {
        AxTargetCopy("Protección activa", "La detección de caídas y los avisos locales están funcionando en este teléfono.", AxTargetTone.POSITIVE)
    } else {
        AxTargetCopy("Protección en pausa", "Activa el monitoreo para detectar caídas y avisar a tus contactos.", AxTargetTone.NEUTRAL)
    }

    fun link(linked: Boolean, personName: String, linkedAtMillis: Long = 0L, now: Long = System.currentTimeMillis()): AxTargetCopy {
        if (!linked) return AxTargetCopy(
            "Sin vínculo activo",
            "Conecta una cuenta para recibir alertas y datos autorizados.",
            AxTargetTone.NEUTRAL,
        )
        val name = personName.trim().ifBlank { "Persona protegida" }
        val freshness = if (linkedAtMillis > 0L) " Actualizado ${freshness(now - linkedAtMillis)}." else ""
        return AxTargetCopy("Vínculo activo · $name", "Puedes consultar únicamente los datos que esa persona comparte.$freshness", AxTargetTone.POSITIVE)
    }

    fun cameraLink(linked: Boolean, cameraName: String): AxTargetCopy = if (linked) {
        AxTargetCopy(
            "Cámara vinculada · ${cameraName.ifBlank { "Cámara AxTarget Care" }}",
            "Las detecciones se guardan aquí y se sincronizan cuando hay Internet. La cámara solo funciona cuando la abres.",
            AxTargetTone.POSITIVE,
        )
    } else {
        AxTargetCopy("Cámara sin vincular", "Escanea el QR de la persona protegida para compartir las detecciones autorizadas.", AxTargetTone.NEUTRAL)
    }

    fun device(state: DeviceConnectionState, lastDataAt: Long?, now: Long = System.currentTimeMillis()): AxTargetCopy {
        val age = if (lastDataAt != null && lastDataAt > 0L) freshness(now - lastDataAt) else "sin datos recibidos"
        return when (state) {
            DeviceConnectionState.CONNECTED -> AxTargetCopy("Conectado ahora", "El equipo está enviando datos. Última señal $age.", AxTargetTone.POSITIVE)
            DeviceConnectionState.SYNCING -> AxTargetCopy("Sincronizando", "Hay una actualización en curso. Última señal $age.", AxTargetTone.INFO)
            DeviceConnectionState.DISCONNECTED -> AxTargetCopy("Desconectado", "El equipo dejó de responder. Última señal $age.", AxTargetTone.WARNING)
            DeviceConnectionState.NO_RECENT_DATA -> AxTargetCopy("Sin datos recientes", "Está registrado, pero su última señal fue $age.", AxTargetTone.WARNING)
            DeviceConnectionState.REGISTERED -> AxTargetCopy("Registrado, sin conexión confirmada", "Todavía no se ha recibido una señal válida de este equipo.", AxTargetTone.NEUTRAL)
            DeviceConnectionState.ERROR -> AxTargetCopy("Error de conexión", "No se pudo consultar el estado del equipo. Puedes reintentar.", AxTargetTone.CRITICAL)
            DeviceConnectionState.UNKNOWN -> AxTargetCopy("Estado desconocido", "No hay información suficiente para confirmar la conexión.", AxTargetTone.NEUTRAL)
        }
    }

    fun sync(pending: Int, failed: Int, online: Boolean, signedIn: Boolean): AxTargetCopy {
        val safePending = pending.coerceAtLeast(0)
        val safeFailed = failed.coerceAtLeast(0)
        return when {
            !signedIn -> AxTargetCopy("Modo local", "Los datos permanecen en este teléfono. Inicia sesión para sincronizarlos.", AxTargetTone.NEUTRAL)
            !online -> AxTargetCopy("Sin Internet", "Tus datos están guardados. $safePending operación(es) esperan conexión.", AxTargetTone.WARNING)
            safeFailed > 0 -> AxTargetCopy("Sincronización con error", "$safeFailed operación(es) agotaron los reintentos; $safePending siguen pendientes.", AxTargetTone.CRITICAL)
            safePending > 0 -> AxTargetCopy("Pendiente de sincronizar", "$safePending operación(es) se enviarán cuando el servicio esté disponible.", AxTargetTone.INFO)
            else -> AxTargetCopy("Sin pendientes locales", "Las colas locales están vacías. Consulta la última confirmación del servidor para conocer la sincronización remota.", AxTargetTone.NEUTRAL)
        }
    }

    fun vitals(hasReading: Boolean, capturedAtMillis: Long, connected: Boolean, now: Long = System.currentTimeMillis()): AxTargetCopy {
        if (!hasReading) return if (connected) {
            AxTargetCopy("Pulsera conectada", "Coloca el dedo en el sensor y espera unos segundos; aún no hay una lectura válida.", AxTargetTone.INFO)
        } else {
            AxTargetCopy("Sin lecturas", "Conecta la pulsera UNO Q o espera una lectura válida. No se muestran valores de ejemplo.", AxTargetTone.NEUTRAL)
        }
        return AxTargetCopy(
            "Última lectura ${freshness(now - capturedAtMillis)}",
            "Datos informativos de la pulsera; no son un diagnóstico médico.",
            if (now - capturedAtMillis <= 10 * 60_000L) AxTargetTone.POSITIVE else AxTargetTone.WARNING,
        )
    }

    fun freshness(ageMs: Long): String {
        if (ageMs < 0) return "en el futuro"
        if (ageMs < 60_000L) return "hace menos de un minuto"
        if (ageMs < 3_600_000L) return "hace ${ageMs / 60_000L} min"
        if (ageMs < 86_400_000L) return "hace ${ageMs / 3_600_000L} h"
        return "hace más de un día"
    }

    /**
     * Parses timestamps returned by the backend and the local database without assuming a single
     * format. Supabase may serialize UTC instants as "Z" or as a numeric offset such as "+00:00".
     * Returns 0 when the value is absent or cannot be interpreted, so callers can say "sin datos"
     * instead of showing a misleading date.
     */
    fun timestampMillis(raw: String): Long {
        val value = raw.trim().takeIf { it.isNotBlank() && !it.equals("null", ignoreCase = true) } ?: return 0L
        val instant = runCatching { java.time.Instant.parse(value) }.getOrNull()
            ?: runCatching { java.time.OffsetDateTime.parse(value).toInstant() }.getOrNull()
            ?: runCatching {
                java.time.LocalDateTime.parse(value).atZone(java.time.ZoneId.systemDefault()).toInstant()
            }.getOrNull()
        return instant?.toEpochMilli() ?: 0L
    }

    fun confirmation(raw: String): String = when (raw.trim().lowercase()) {
        "pending" -> "Sin confirmar"
        "confirmed" -> "Confirmada"
        "false_alarm", "dismissed" -> "Falsa alarma"
        "cancelled", "canceled" -> "Cancelada"
        "attended" -> "Atendida"
        "closed" -> "Cerrada"
        else -> raw.replace('_', ' ').replaceFirstChar { it.uppercase() }.ifBlank { "Sin estado" }
    }

    fun source(raw: String): String = when (raw.trim().lowercase().replace('_', ' ')) {
        "camera ai", "camera" -> "Cámara"
        "phone sensor", "phone motion", "phone accelerometer", "accelerometer" -> "Sensores del teléfono"
        "wearable", "arduino", "uno q" -> "Pulsera"
        "manual", "user action" -> "Registro manual"
        "other", "system" -> "Sistema"
        else -> raw.replace('_', ' ').replaceFirstChar { it.uppercase() }.ifBlank { "Origen no indicado" }
    }

    fun classification(raw: String): String = when (raw.trim().lowercase().replace('_', ' ')) {
        "possible fall", "fall" -> "Posible caída"
        "normal motion" -> "Movimiento normal"
        "camera session" -> "Sesión de cámara"
        "cancelled", "canceled" -> "Alerta cancelada"
        else -> raw.replace('_', ' ').replaceFirstChar { it.uppercase() }.ifBlank { "Evento" }
    }

    fun medicationStatus(raw: String): String = when (raw) {
        "pending" -> "Pendiente de confirmar"
        "taken" -> "Tomada · confirmada"
        "skipped" -> "No tomada · confirmada"
        "overdue" -> "Vencida · sin confirmar"
        "snoozed" -> "Pospuesta"
        else -> raw.replace('_', ' ').replaceFirstChar { it.uppercase() }.ifBlank { "Sin estado" }
    }
}
