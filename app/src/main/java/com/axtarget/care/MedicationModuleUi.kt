package com.axtarget.care

import android.Manifest
import android.app.Activity
import android.app.AlarmManager
import android.app.AlertDialog
import android.app.DatePickerDialog
import android.app.Dialog
import android.app.TimePickerDialog
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Build
import android.provider.Settings
import android.text.InputType
import android.text.format.DateFormat
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Switch
import android.widget.TextView
import androidx.core.app.ActivityCompat
import org.json.JSONArray
import java.text.SimpleDateFormat
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Date
import java.util.Locale
import java.util.UUID
import java.util.concurrent.Executors

/** Small view/controller module kept outside MainActivity to avoid growing the main screen logic. */
internal class MedicationModuleUi(
    private val activity: Activity,
    private val repository: MedicationRepository,
    private val ownerId: String,
    private val readOnly: Boolean,
    private val dark: Boolean,
    private val sessionActive: Boolean = true,
    private val currentUserId: String = "",
    private val scanner: MedicationLabelScanner? = null,
    private val pickPrescriptionAttachment: (((Uri?) -> Unit) -> Unit)? = null,
    private val onBack: () -> Unit,
) {
    private val db = repository.database
    private val tz = AxTargetDesign(activity, dark, AccountStorage.capture(activity).getSharedPreferences("axtarget_native", Context.MODE_PRIVATE).getBoolean("simple_accessibility", false))
    private val v5 = AxTargetV5(activity, tz)
    private val ink get() = tz.ink
    private val muted get() = tz.muted
    private val accent get() = tz.accent
    private val paper get() = tz.paper
    private val cardColor get() = tz.cardColor
    private val mint get() = tz.mint
    private val softSurface get() = tz.softSurface
    private val outline get() = tz.outline
    private var syncState: TextView? = null
    private var parent: LinearLayout? = null
    private var initialSyncStarted = false
    private var adherenceDays = 7

    fun render(target: LinearLayout) {
        parent = target
        if (!readOnly) {
            MedicationReminderScheduler.synchronizeAll(activity)
            db.markOverdue(ownerId)
        }

        val currentMedications = visibleMedications(includeDeleted = false)
        if (!readOnly) {
            medicationOverview(target, currentMedications.isEmpty())
            if (currentMedications.isEmpty()) {
                if (!initialSyncStarted && !ownerId.startsWith("local:")) {
                    initialSyncStarted = true
                    syncNow(silent = true)
                }
                return
            }
        } else {
            v5.header(target, "Medicamentos", "Tomas y recordatorios compartidos.", gapBelow = 33)
        }
        if (readOnly && ownerId.isNotBlank() && !sessionActive) {
            tz.banner(
                target,
                "Sesión vencida",
                "Inicia sesión desde Ajustes para consultar o actualizar los medicamentos compartidos.",
                AxTargetDesign.Tone.WARNING,
                iconRes = R.drawable.ic_lock,
            )
        }
        if (readOnly && ownerId.isBlank()) {
            if (sessionActive) {
                tz.emptyState(
                    target,
                    "Sin persona vinculada",
                    "Vincula primero una cuenta de persona protegida para consultar sus medicamentos compartidos.",
                    iconRes = R.drawable.ic_user,
                )
            } else {
                tz.emptyState(
                    target,
                    "Inicia sesión otra vez",
                    "Tu vínculo con la persona protegida sigue activo, pero la sesión terminó. Vuelve a iniciar sesión para consultar los medicamentos compartidos.",
                    iconRes = R.drawable.ic_lock,
                )
            }
            return
        }
        if (readOnly) {
            tz.banner(
                target,
                "Tomas compartidas",
                "Solo aparecen los medicamentos compartidos. Puedes confirmar sus tomas; la persona protegida conserva el control de horarios y medicamentos.",
                AxTargetDesign.Tone.INFO,
                iconRes = R.drawable.ic_lock,
            )
        }
        if (!readOnly && !ownerId.startsWith("local:")) {
            // Sharing used to live at the very bottom of this screen, so the caregiver's list stayed
            // empty without the wearer ever noticing there was anything left to share.
            val unshared = db.medications(ownerId).count { !it.shareWithCaregiver && !it.isDeleted && it.isActive }
            if (unshared > 0) {
                val shareCard = card(target)
                shareCard.addView(label("Tu cuidador/a no puede verlos todavía", ink, 18, true))
                shareCard.addView(label(
                    "Tienes ${AxTargetText.count(unshared, "medicamento")} sin compartir. El cuidador o cuidadora solo ve los que marques como compartidos.",
                    muted, 14,
                ))
                shareCard.addView(button("Compartir con mi cuidador/a", false, R.drawable.ic_user) { confirmShareAll() })
            }
        }

        val next = nextIntakes()
        val summary = card(target)
        val summaryHeader = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        summaryHeader.addView(
            label(if (readOnly) "PRÓXIMAS TOMAS COMPARTIDAS" else "PRÓXIMAS TOMAS", accent, 12, true),
            LinearLayout.LayoutParams(0, -2, 1f),
        )
        summaryHeader.addView(tz.statusPill(AxTargetText.count(next.size, "programada", "programadas"), AxTargetDesign.Tone.BRAND, withDot = false))
        summary.addView(summaryHeader)
        if (next.isEmpty()) {
            summary.addView(label("No hay tomas programadas próximas.", ink, 17, true).apply { setPadding(0, dp(8), 0, 0) })
        }
        next.take(3).forEach { (med, at) ->
            val row = LinearLayout(activity).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(0, dp(10), 0, 0)
            }
            row.addView(label(formatTime(at), ink, 20, true))
            row.addView(label(med.name, ink, 16, true))
            row.addView(label(doseLine(med), muted, 14))
            row.contentDescription = "Próxima toma a las ${spokenTime(at)}: ${med.name}, ${doseLine(med)}"
            summary.addView(row)
        }

        val adherence = adherenceSummary(adherenceDays)
        val adherenceCard = card(target)
        adherenceCard.addView(label("Seguimiento de adherencia", ink, 19, true))
        adherenceCard.addView(label("Últimos $adherenceDays días · solo horarios ya vencidos", muted, 14))
        tz.segmented(
            adherenceCard,
            listOf("7 días", "14 días", "30 días"),
            listOf(7, 14, 30).indexOf(adherenceDays).coerceAtLeast(0),
        ) { index ->
            adherenceDays = listOf(7, 14, 30)[index]
            rerender()
        }
        val percentage = adherence.percentage
        if (percentage != null) {
            val percentageRow = LinearLayout(activity).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(0, dp(10), 0, 0)
            }
            percentageRow.addView(label("$percentage%", accent, 30, true), LinearLayout.LayoutParams(0, -2, 1f))
            percentageRow.addView(
                tz.statusPill(
                    adherenceToneLabel(adherence),
                    adherenceTone(adherence),
                    withDot = true,
                ),
            )
            adherenceCard.addView(percentageRow)
            adherenceCard.addView(tz.progress(percentage, height = 10), LinearLayout.LayoutParams(-1, dp(10)).apply { topMargin = dp(8) })
            adherenceCard.addView(
                label(
                    "${AxTargetText.count(adherence.taken, "tomada", "tomadas")} · ${AxTargetText.count(adherence.pending, "pendiente", "pendientes")} · ${AxTargetText.count(adherence.omitted, "omitida", "omitidas")} de ${AxTargetText.count(adherence.scheduledDue, "programada", "programadas")}",
                    muted, 14,
                ),
            )
            adherenceCard.contentDescription = "Adherencia de los últimos $adherenceDays días: $percentage por ciento. " +
                "${adherence.taken} tomas registradas como tomadas, ${adherence.pending} pendientes y ${adherence.omitted} omitidas."
        } else {
            adherenceCard.addView(label("Aún no hay tomas vencidas en este periodo.", ink, 16, true).apply { setPadding(0, dp(10), 0, 0) })
            adherenceCard.addView(label("La adherencia se calcula solo con horarios que ya pasaron; las tomas futuras no la reducen.", muted, 14))
        }

        val today = card(target)
        today.addView(label("Tomas de hoy", ink, 20, true))
        val todayIntakes = todayIntakes()
        if (todayIntakes.isEmpty()) {
            today.addView(label("Todavía no hay horarios registrados para hoy.", muted, 15).apply { setPadding(0, dp(4), 0, dp(8)) })
        }
        todayIntakes.forEach { intake -> intakeCard(today, intake) }

        target.addView(label("Lista de medicamentos", ink, 21, true).apply { setPadding(dp(4), dp(12), 0, dp(4)) })
        if (currentMedications.isEmpty()) {
            tz.emptyState(
                target,
                if (readOnly) "Sin medicamentos compartidos" else "Aún no hay medicamentos",
                if (readOnly) {
                    "La persona protegida no ha compartido medicamentos contigo. Solo verás los que autorice."
                } else {
                    "Agrega el primer medicamento para programar recordatorios y registrar cada toma."
                },
                if (readOnly) null else "Agregar medicamento",
                if (readOnly) null else ({ showMedicationForm(null) }),
                R.drawable.ic_medication,
            )
        }
        currentMedications.forEach { medicationCard(target, it) }
        if (readOnly) target.addView(button("Ver historial de tomas", false, R.drawable.ic_calendar) { showHistory() })

        val syncCard = card(target)
        syncCard.addView(label(if (readOnly) "Datos compartidos" else "Guardado y sincronización", ink, 18, true))
        syncState = label(
            when {
                readOnly -> "Puedes confirmar las tomas compartidas; la persona protegida controla horarios y medicamentos."
                ownerId.startsWith("local:") -> "Disponible sin Internet. Se guarda en este teléfono."
                else -> "Los cambios se guardan primero en este teléfono y se sincronizan con Supabase."
            }, muted, 14,
        ).also(syncCard::addView)
        if (!readOnly && Build.VERSION.SDK_INT >= 33 && activity.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            syncCard.addView(button("Permitir recordatorios", false, R.drawable.ic_alert) {
                ActivityCompat.requestPermissions(activity, arrayOf(Manifest.permission.POST_NOTIFICATIONS), REQUEST_NOTIFICATIONS)
            })
        }
        if (!readOnly && Build.VERSION.SDK_INT >= 31 && !MedicationReminderScheduler.canUseExactAlarms(activity)) {
            syncCard.addView(label("Android puede retrasar avisos. Si quieres horarios más precisos, permite alarmas exactas; si no, la app usará avisos aproximados.", muted, 14))
            syncCard.addView(button("Configurar horarios precisos", false) { requestExactAlarmPermission() })
        }
        if (readOnly && ownerId.isNotBlank()) {
            // Without this action the caregiver could only wait for the automatic sync, with no way
            // to tell an empty list apart from a failed download.
            syncCard.addView(button("Actualizar medicamentos compartidos", false, R.drawable.ic_sync) { syncNow() })
        }
        if (!readOnly) {
            syncCard.addView(button("Sincronizar ahora", false, R.drawable.ic_sync) { syncNow() })
            if (!ownerId.startsWith("local:")) {
                syncCard.addView(button("Compartir todos con mi cuidador/a", false, R.drawable.ic_user) { confirmShareAll() })
            }
        }

        target.addView(label("AxTarget Care registra la dosis que tú escribes. No recomienda ni cambia tratamientos.", muted, 13).apply { setPadding(dp(4), dp(16), dp(4), 0) })
        if (!initialSyncStarted && ownerId.isNotBlank() && !ownerId.startsWith("local:")) {
            initialSyncStarted = true
            syncNow(silent = true)
        }
    }


    private fun medicationOverview(target: LinearLayout, emptyList: Boolean) {
        v5.header(target, "Medicamentos", "Tus tomas, a tu ritmo.", gapBelow = 27)
        val next = nextIntakes().firstOrNull()
        val hero = v5.panel(target, mint, radius = 29, padding = 19, margin = 24)
        val row = v5.horizontal()
        row.addView(v5.column().apply {
            addView(v5.label("PLAN DEL DÍA", tz.positive))
            v5.gap(this, 18)
            addView(v5.title(if (next == null) "Tu rutina\nempieza aquí." else "Tu próxima toma", 28))
        }, LinearLayout.LayoutParams(0, -2, 1f))
        row.addView(v5.art(R.drawable.v5_art_medication), LinearLayout.LayoutParams(dp(103), dp(98)).apply { marginEnd = dp(5) })
        hero.addView(row)
        v5.gap(hero, 25)
        hero.addView(v5.text(next?.let { formatTime(it.second) + " · " + it.first.name } ?: "Sin tomas programadas", 14, tz.positive))
        v5.gap(hero, 10)
        hero.addView(v5.text(next?.let { doseLine(it.first) } ?: "Añade un medicamento y define su horario.", 12, tz.positive))
        v5.gap(hero, 4)
        v5.action(target, "Añadir medicamento", R.drawable.ic_plus, margin = 26) { showMedicationForm(null) }
        v5.section(target, "Tu registro")
        val records = v5.panel(target, padding = 0, margin = 28)
        v5.row(records, "Historial de tomas", "Próximas, registradas u omitidas", R.drawable.v5_clock, minHeight = 68, divider = true) { showHistory() }
        v5.row(records, "Privacidad", "Elige qué registros compartir", R.drawable.v5_lock, mint, tz.positive, minHeight = 68) {
            val help = AlertDialog.Builder(activity).setTitle("Privacidad de medicamentos")
                .setMessage("Elige qué medicamentos compartes al guardarlos o editarlos. Solo una persona vinculada puede consultar las tomas compartidas.")
                .setNegativeButton("Cerrar", null)
            if (!emptyList && !ownerId.startsWith("local:")) {
                help.setNeutralButton("Compartir todos") { _, _ -> confirmShareAll() }
            }
            help.show()
        }
        v5.note(target, "Los recordatorios configurados\nfuncionan sin Internet.", R.drawable.v5_clock)
    }

    private fun medicationCard(target: LinearLayout, medication: Medication) {
        val item = card(target)
        val tone = when {
            medication.isDeleted -> AxTargetDesign.Tone.NEUTRAL
            medication.isActive -> AxTargetDesign.Tone.SUCCESS
            else -> AxTargetDesign.Tone.WARNING
        }
        val tag = when {
            medication.isDeleted -> "Archivado"
            medication.isActive -> "Activo"
            else -> "Pausado"
        }
        val header = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        val titles = LinearLayout(activity).apply { orientation = LinearLayout.VERTICAL }
        titles.addView(label(medication.name, ink, 20, true))
        titles.addView(label(doseLine(medication), accent, 15, true))
        header.addView(titles, LinearLayout.LayoutParams(0, -2, 1f))
        header.addView(tz.statusPill(tag, tone))
        item.addView(header)
        item.addView(label(
            medication.frequency.takeIf(String::isNotBlank)?.let { "$it · ${if (medication.remindersEnabled) "con recordatorios" else "sin recordatorios"} " }
                ?: "Registro sin horario de toma",
            muted, 14,
        ).apply { setPadding(0, dp(4), 0, 0) })

        item.addView(label("Horario", muted, 12, true).apply { setPadding(0, dp(10), 0, 0) })
        val scheduleValue = medication.scheduleTimes.joinToString(" · ").ifBlank { "Sin horario definido" }
        item.addView(label(scheduleValue, ink, 17, true))
        MedicationSchedulePolicy.intervalHours(medication.frequency)?.let { hours ->
            item.addView(
                label(
                    "Se repite cada $hours horas desde las ${MedicationSchedulePolicy.intervalAnchor(medication.scheduleTimes)}",
                    muted, 13,
                ),
            )
        }
        item.addView(
            label("Desde ${formatLocalDate(medication.startDate)}${medication.endDate?.let { " hasta ${formatLocalDate(it)}" }.orEmpty()}", muted, 14),
        )
        if (medication.instructions.isNotBlank()) {
            item.addView(label("Indicaciones", muted, 12, true).apply { setPadding(0, dp(8), 0, 0) })
            item.addView(label(medication.instructions, muted, 14))
        }
        if (medication.currentStock != null) {
            val low = medication.minimumStockAlert?.let { medication.currentStock <= it } == true
            item.addView(label(
                "Existencias: ${medication.currentStock}${medication.minimumStockAlert?.let { " · mínimo $it" }.orEmpty()}" +
                    if (low) " · Reposición próxima" else "",
                if (low) tz.warning else muted, 13, low,
            ).apply { setPadding(0, dp(8), 0, 0) })
        }
        val shareRow = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(10), 0, 0)
        }
        shareRow.addView(
            tz.statusPill(
                if (medication.shareWithCaregiver) "Compartido con cuidador/a" else "Privado en esta cuenta",
                if (medication.shareWithCaregiver) AxTargetDesign.Tone.INFO else AxTargetDesign.Tone.NEUTRAL,
                withDot = false,
                iconRes = if (medication.shareWithCaregiver) R.drawable.ic_user else R.drawable.ic_lock,
            ),
        )
        item.addView(shareRow)
        item.contentDescription = buildString {
            append("${medication.name}. ${doseLine(medication)}. $tag. ${medication.frequency}. ")
            append("Horario: ${spokenSchedule(medication.scheduleTimes)}. ")
            append(if (medication.shareWithCaregiver) "Compartido con cuidador o cuidadora." else "Privado en esta cuenta.")
        }
        item.addView(button("Consultar detalles", false, R.drawable.ic_info) { showDetails(medication) })
        if (!readOnly && !medication.isDeleted) {
            item.addView(button("Editar", false, R.drawable.ic_edit) { showMedicationForm(medication) })
            item.addView(
                button("Eliminar medicamento", false, R.drawable.ic_trash) { confirmDelete(medication) }.apply {
                    setTextColor(tz.critical)
                },
            )
        }
    }

    private fun intakeCard(target: LinearLayout, intake: MedicationIntake) {
        val medication = db.getMedication(ownerId, intake.medicationId) ?: return
        val tile = card(target)
        val status = displayStatus(intake)
        val taken = intake.status == "taken"
        // El cuidador vinculado también puede confirmar tomas desde su teléfono, siempre que su
        // sesión esté activa (necesita auth.uid() para firmar la acción con actor_user_id).
        val actionable = intake.status in setOf("pending", "snoozed", "overdue") && repository.canActOnIntake(intake.id)
        val tone = when {
            taken -> AxTargetDesign.Tone.SUCCESS
            intake.status == "skipped" || intake.status == "overdue" -> AxTargetDesign.Tone.DANGER
            intake.status == "snoozed" || intake.status == "pending" -> AxTargetDesign.Tone.WARNING
            else -> AxTargetDesign.Tone.NEUTRAL
        }
        val shortStatus = when (intake.status) {
            "taken" -> "Tomada"
            "skipped" -> "Omitida"
            "overdue" -> "Vencida"
            "snoozed" -> "Pospuesta"
            "pending" -> "Pendiente"
            else -> "Sin estado"
        }
        val header = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        // Circular tactile check, mirroring the iOS Health dose control.
        val checkBadge = tz.coloredBadge(
            when {
                taken -> R.drawable.ic_check_circle
                intake.status == "skipped" -> R.drawable.ic_close
                else -> R.drawable.ic_circle
            },
            when {
                taken -> mint
                intake.status == "skipped" -> tz.criticalSurface
                intake.status == "snoozed" || intake.status == "overdue" -> tz.warningSurface
                else -> softSurface
            },
            when {
                taken -> tz.positive
                intake.status == "skipped" -> tz.critical
                intake.status == "snoozed" || intake.status == "overdue" -> tz.warning
                else -> accent
            },
            44,
        )
        val check = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            background = tz.ripple(0x1F0E48D6, tz.rounded(Color.TRANSPARENT, 999), 999)
            isClickable = actionable
            isFocusable = actionable
            if (actionable) {
                setOnClickListener { actOnIntake(intake.id, "taken") }
                contentDescription = "Registrar ${medication.name} como tomada"
            }
        }
        check.addView(checkBadge, LinearLayout.LayoutParams(dp(44), dp(44)))
        header.addView(check, LinearLayout.LayoutParams(dp(52), dp(52)))
        val copy = LinearLayout(activity).apply { orientation = LinearLayout.VERTICAL }
        copy.addView(label(medication.name, ink, 17, true))
        copy.addView(label(doseLine(medication), muted, 13))
        copy.addView(label(formatTime(intake.scheduledAtMillis), accent, 13, true))
        header.addView(copy, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = dp(8) })
        header.addView(tz.statusPill(shortStatus, tone))
        tile.addView(header)
        tile.contentDescription = "${spokenTime(intake.scheduledAtMillis)}: ${medication.name}, ${doseLine(medication)}. Estado: $status."
        if (taken) {
            tile.alpha = 0.78f
            val subject = actorSubject(intake)
            val at = intake.actionAtMillis
            val line = buildString {
                if (at != null) append("Registrada a las ${formatTime(at)}") else append("Registrada")
                if (subject != null) append(" · por $subject")
            }
            tile.addView(label(line, muted, 12).apply { setPadding(0, dp(4), 0, 0) })
        } else if (intake.status == "skipped") {
            tile.alpha = 0.72f
            actorSubject(intake)?.let { who ->
                tile.addView(label("Omitida por $who", muted, 12).apply { setPadding(0, dp(4), 0, 0) })
            }
        }
        if (actionable) {
            tile.addView(button("Registrar toma", true, R.drawable.ic_check_circle) { actOnIntake(intake.id, "taken") })
            val secondary = LinearLayout(activity).apply { orientation = LinearLayout.HORIZONTAL }
            secondary.addView(button("Omitir", false) { actOnIntake(intake.id, "skipped") }, LinearLayout.LayoutParams(0, -2, 1f))
            if (intake.snoozeCount == 0) {
                secondary.addView(button("Posponer 10 min", false) { actOnIntake(intake.id, "snoozed") },
                    LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = dp(8) })
            }
            tile.addView(secondary, LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(8) })
        } else if (readOnly && !sessionActive && intake.status in setOf("pending", "snoozed", "overdue")) {
            tile.addView(label("Inicia sesión para poder confirmar esta toma.", muted, 12).apply { setPadding(0, dp(6), 0, 0) })
        }
    }

    /** Sujeto legible de quién confirmó la toma, para la trazabilidad visible en la tarjeta. */
    private fun actorSubject(intake: MedicationIntake): String? {
        val actor = intake.actorUserId?.takeIf(String::isNotBlank) ?: return null
        return when {
            currentUserId.isNotBlank() && actor == currentUserId -> "ti"
            actor == ownerId -> if (readOnly) "la persona protegida" else "ti"
            else -> "otra cuenta vinculada"
        }
    }

    private data class PrescriptionReview(
        val scan: MedicationScanResult,
        val prescription: MedicationPrescription? = null,
        val index: Int = 0,
    ) {
        val medication get() = scan.entries[index]
        val hasNext get() = index + 1 < scan.entries.size
    }

    private fun showMedicationForm(existing: Medication?, review: PrescriptionReview? = null) {
        if (readOnly) return
        var selectedStart = existing?.startDate ?: LocalDate.now().toString()
        var selectedEnd = existing?.endDate
        val selectedTimes = (existing?.scheduleTimes ?: emptyList()).toMutableList()

        var frequency = existing?.frequency ?: "Diaria"
        var waitingForFirstTime = false
        var waitingForFrequency = existing == null
        var anchor = existing?.let { MedicationSchedulePolicy.intervalAnchor(it.scheduleTimes) }
            ?: selectedTimes.minOrNull() ?: "08:00"
        val dialog = Dialog(activity, if (dark) android.R.style.Theme_Material_NoActionBar else android.R.style.Theme_Material_Light_NoActionBar)
        val root = v5.column().apply {
            setBackgroundColor(paper)
            setPadding(dp(20), dp(27), dp(20), 0)
            isFocusableInTouchMode = true
        }
        val scroll = ScrollView(activity).apply { isFillViewport = true; isVerticalScrollBarEnabled = false }
        val content = v5.column().apply { setPadding(0, 0, 0, dp(24)) }
        scroll.addView(content)
        root.addView(scroll, LinearLayout.LayoutParams(-1, -1))
        content.addView(v5.iconButton(R.drawable.v5_back, "Volver a Medicamentos") { dialog.dismiss() },
            LinearLayout.LayoutParams(dp(44), dp(44)))
        v5.gap(content, 13)
        v5.header(content, if (existing == null) "Nuevo medicamento" else "Editar medicamento",
            review?.let { "Medicamento ${it.index + 1} de ${it.scan.entries.size} · Revisa los datos con tu receta." }
                ?: "Revisa la información de tu receta.", gapBelow = 34)
        val scanSlot = v5.column()
        content.addView(scanSlot)
        v5.section(content, "Datos del medicamento")
        val name = v5.field(content, "Nombre comercial", existing?.name.orEmpty(), "Ej. Tempra", marginBelow = 12)
        val activeIngredient = input(content, "Principio activo (opcional)", existing?.activeIngredient.orEmpty(), hintText = "Ej. Paracetamol")
        val concentration = input(content, "Concentración (opcional)", existing?.concentration.orEmpty(), hintText = "Ej. 500 mg o 250 mg/5 ml")
        val pharmaceuticalForm = input(content, "Forma farmacéutica (opcional)", existing?.pharmaceuticalForm.orEmpty(), hintText = "Tableta, jarabe, gotas…")
        val administrationRoute = input(content, "Vía de administración (opcional)", existing?.administrationRoute.orEmpty(), hintText = "Oral, tópica, oftálmica…")
        val amountPerDose = input(content, "Cantidad por toma (opcional)", existing?.amountPerDose.orEmpty(), hintText = "Ej. 1.5 tabletas o 10 ml")
        val dose = v5.field(content, "Dosis indicada (opcional)", existing?.prescribedDose.orEmpty(), "La dosis que te indicaron", marginBelow = 12)
        val ingestionInstructions = input(content, "Instrucciones de ingesta (opcional)", existing?.ingestionInstructions.orEmpty(), hintText = "En ayunas, con alimentos…")
        val presentation = input(content, "Presentación del envase (opcional)", existing?.presentation.orEmpty(), hintText = "Ej. caja con 30 tabletas")
        val currentStock = input(content, "Existencias actuales (opcional)", existing?.currentStock?.toString().orEmpty(), hintText = "Número de unidades disponibles")
            .apply { inputType = InputType.TYPE_CLASS_NUMBER }
        val minimumStock = input(content, "Avisar cuando queden (opcional)", existing?.minimumStockAlert?.toString().orEmpty(), hintText = "Umbral mínimo de existencias")
            .apply { inputType = InputType.TYPE_CLASS_NUMBER }
        val instructions = input(content, "Notas o indicaciones (opcional)", existing?.instructions.orEmpty(),
            multiline = true, hintText = "Notas adicionales del medicamento")
        v5.section(content, "Dosis y horarios")
        content.addView(v5.text("Primera toma", 13, muted))
        v5.gap(content, 9)
        val firstDose = v5.action(content, "Elige fecha y hora", R.drawable.v5_clock, cardColor, accent,
            margin = 17, trailingIcon = true) {}
        firstDose.setTextColor(muted)
        content.addView(v5.text("Frecuencia", 13, muted))
        v5.gap(content, 9)
        val frequencySlot = v5.column()
        content.addView(frequencySlot)
        val timeList = v5.column()
        content.addView(timeList)
        val endButton = v5.action(content, "", fill = cardColor, fg = accent) {}
        fun setEndLabel() {
            endButton.text = selectedEnd?.let { "Termina · " + formatLocalDate(it) } ?: "Añadir fecha final"
            endButton.contentDescription = endButton.text
        }
        setEndLabel()
        endButton.setOnClickListener { showDatePicker(selectedEnd ?: selectedStart) { selectedEnd = it; setEndLabel() } }
        v5.action(content, "Quitar fecha final", fill = cardColor, fg = accent) { selectedEnd = null; setEndLabel() }
        val currentFrequency = v5.action(content, if (waitingForFrequency) "Elegir frecuencia" else frequency, fill = cardColor, fg = accent) {}
        val active = tz.switchRow(content, "Activar recordatorios", "Define una dosis y horario para recibir avisos.",
            value = existing?.remindersEnabled ?: false, action = {})
        val sharing = v5.panel(content, padding = 11, margin = 24)
        val shareWithCaregiver = v5.toggleRow(sharing, "Compartir con cuidador", "Solo con un vínculo autorizado",
            R.drawable.v5_people, existing?.shareWithCaregiver ?: false)

        val formError = v5.text("", 14, tz.onCriticalSurface, bold = true).apply { visibility = View.GONE }
        content.addView(formError)
        val footer = v5.column()
        content.addView(footer)

        fun pickTime(value: String, onPicked: (String) -> Unit) {
            val parts = value.split(':')
            TimePickerDialog(activity, { _, hour, minute ->
                onPicked(String.format(Locale.ROOT, "%02d:%02d", hour, minute))
            }, parts.firstOrNull()?.toIntOrNull() ?: 8, parts.getOrNull(1)?.toIntOrNull() ?: 0,
                DateFormat.is24HourFormat(activity)).show()
        }

        val labels = listOf("Horas fijas", "Cada 8 h", "Cada 12 h", "Cada 24 h")
        val frequencies = listOf("Diaria", "Cada 8 horas", "Cada 12 horas", "Cada 24 horas")
        fun refreshSchedule() {
            val interval = MedicationSchedulePolicy.intervalHours(frequency)
            val first = if (interval == null) selectedTimes.minOrNull() else anchor.takeUnless { waitingForFirstTime }
            firstDose.text = if (first == null) "Elige fecha y hora" else formatLocalDate(selectedStart) + " · " + first
            firstDose.contentDescription = "Primera toma. " + firstDose.text
            currentFrequency.text = if (waitingForFrequency) "Elegir frecuencia" else frequency
            currentFrequency.contentDescription = "Frecuencia. " + currentFrequency.text
            timeList.removeAllViews()
            if (interval == null) {
                selectedTimes.sorted().forEach { time ->
                    val row = v5.horizontal()
                    row.addView(v5.text(time, 17), LinearLayout.LayoutParams(0, -2, 1f))
                    row.addView(tz.textAction("Quitar $time", { selectedTimes.remove(time); refreshSchedule() }))
                    timeList.addView(row)
                }
                v5.action(timeList, "Añadir horario", R.drawable.ic_plus, cardColor, accent) {
                    pickTime(selectedTimes.lastOrNull() ?: anchor) { time ->
                        if (time in selectedTimes) toast("Ese horario ya está agregado.")
                        else { selectedTimes.add(time); waitingForFirstTime = false; refreshSchedule() }
                    }
                }
            } else if (!waitingForFirstTime) {
                timeList.addView(v5.text(MedicationSchedulePolicy.intervalTimes(anchor, interval).orEmpty().joinToString(" · "),
                    14, muted))
            }
            frequencySlot.removeAllViews()
            val mode = if (waitingForFrequency) -1 else frequencies.indexOf(frequency)
                .let { i -> if (i < 0 && interval == null) 0 else i }
            v5.segments(frequencySlot, labels, mode) { i ->
                if (interval == null) anchor = selectedTimes.minOrNull() ?: anchor
                frequency = frequencies[i]
                waitingForFrequency = false
                refreshSchedule()
            }
        }
        firstDose.setOnClickListener {
            showDatePicker(selectedStart) { chosen ->
                val interval = MedicationSchedulePolicy.intervalHours(frequency)
                val first = if (interval == null) selectedTimes.minOrNull() else anchor
                pickTime(first ?: anchor) { time ->
                    if (interval == null && first != time && time in selectedTimes) {
                        toast("Ese horario ya está agregado.")
                    } else {
                        selectedStart = chosen
                        if (interval == null) {
                            if (first != null) selectedTimes.remove(first)
                            selectedTimes.add(time)
                        }
                        anchor = time
                        waitingForFirstTime = false
                        refreshSchedule()
                    }
                }
            }
        }
        currentFrequency.setOnClickListener {
            val options = MedicationSchedulePolicy.frequencyOptions
            AlertDialog.Builder(activity).setTitle("Frecuencia").setItems(options.toTypedArray()) { _, i ->
                if (MedicationSchedulePolicy.intervalHours(frequency) == null) anchor = selectedTimes.minOrNull() ?: anchor
                frequency = options[i]
                waitingForFrequency = false
                refreshSchedule()
            }.show()
        }
        refreshSchedule()
        active.setOnCheckedChangeListener { _, enabled ->
            if (enabled && existing == null && selectedTimes.isEmpty()) waitingForFirstTime = true
            refreshSchedule()
        }

        val labelScanner = scanner
        fun applyGuess(guess: MedicationLabelGuess) {
            if (guess.name.isNotBlank()) name.setText(guess.name)
            if (guess.activeIngredient.isNotBlank()) activeIngredient.setText(guess.activeIngredient)
            if (guess.concentration.isNotBlank()) concentration.setText(guess.concentration)
            else if (guess.dose.isNotBlank() && review == null) concentration.setText(guess.dose)
            if (guess.pharmaceuticalForm.isNotBlank()) pharmaceuticalForm.setText(guess.pharmaceuticalForm)
            if (guess.administrationRoute.isNotBlank()) administrationRoute.setText(guess.administrationRoute)
            if (guess.amountPerDose.isNotBlank()) amountPerDose.setText(guess.amountPerDose)
            if (guess.presentation.isNotBlank()) presentation.setText(guess.presentation)
            if (guess.dose.isNotBlank()) dose.setText(guess.dose)
            if (guess.ingestionInstructions.isNotBlank()) ingestionInstructions.setText(guess.ingestionInstructions)
            if (guess.instructions.isNotBlank()) instructions.setText(guess.instructions)
            guess.currentStock?.let { currentStock.setText(it.toString()) }
            guess.minimumStockAlert?.let { minimumStock.setText(it.toString()) }
            if (guess.frequency in MedicationSchedulePolicy.frequencyOptions) {
                frequency = guess.frequency
                waitingForFrequency = false
            } else if (existing == null) {
                waitingForFrequency = true
            }
            if (guess.anchorTime.isNotBlank()) {
                anchor = guess.anchorTime
                if (MedicationSchedulePolicy.intervalHours(frequency) == null) {
                    val previousFirst = selectedTimes.minOrNull()
                    if (previousFirst != null) selectedTimes.remove(previousFirst)
                    if (anchor !in selectedTimes) selectedTimes.add(anchor)
                }
                waitingForFirstTime = false
            } else if (existing == null && selectedTimes.isEmpty()) {
                waitingForFirstTime = true
            }
            refreshSchedule()
        }

        fun fillReview() {
            if (review == null) return
            applyGuess(review.medication)
            if (review.scan.notes.isNotBlank()) {
                val notes = v5.panel(scanSlot, tz.brandSoft, radius = 22, padding = 12, margin = 18)
                notes.addView(v5.text("Notas generales de la receta", 15, ink, bold = true))
                notes.addView(v5.text(review.scan.notes, 14, muted))
            }
        }

        fun details(guess: MedicationLabelGuess, isLabel: Boolean = false) = buildString {
            if (guess.name.isNotBlank()) appendLine(guess.name)
            val strengthValue = guess.concentration.ifBlank { if (isLabel) guess.dose else "" }
            if (strengthValue.isNotBlank()) appendLine("Concentración: $strengthValue")
            if (guess.activeIngredient.isNotBlank()) appendLine("Principio activo: ${guess.activeIngredient}")
            if (guess.dose.isNotBlank() && !isLabel) appendLine("Dosis indicada: ${guess.dose}")
            if (guess.amountPerDose.isNotBlank()) appendLine("Cantidad por toma: ${guess.amountPerDose}")
            if (guess.pharmaceuticalForm.isNotBlank()) appendLine("Forma: ${guess.pharmaceuticalForm}")
            if (guess.administrationRoute.isNotBlank()) appendLine("Vía: ${guess.administrationRoute}")
            if (guess.presentation.isNotBlank()) appendLine("Presentación: ${guess.presentation}")
            if (guess.frequency.isNotBlank()) appendLine("Frecuencia: ${guess.frequency}")
            if (guess.anchorTime.isNotBlank()) appendLine("Hora: ${guess.anchorTime}")
            if (guess.ingestionInstructions.isNotBlank()) appendLine("Ingesta: ${guess.ingestionInstructions}")
            if (guess.instructions.isNotBlank()) append(guess.instructions)
        }.trim()

        fun showRecognizedText(text: String) {
            AlertDialog.Builder(activity)
                .setTitle("Texto leído en el teléfono")
                .setMessage(text.ifBlank { "No se detectó texto legible." })
                .setPositiveButton("Cerrar", null)
                .show()
        }

        var scanAgain: () -> Unit = {}

        fun showPrescriptionMetadata(scan: MedicationScanResult) {
            var issueDate = scan.prescription.issueDate.ifBlank { LocalDate.now().toString() }
            var attachmentUri: String? = null
            val metadataDialog = Dialog(activity, if (dark) android.R.style.Theme_Material_NoActionBar else android.R.style.Theme_Material_Light_NoActionBar)
            val metadataRoot = v5.column().apply {
                setBackgroundColor(paper)
                setPadding(dp(20), dp(27), dp(20), 0)
                isFocusableInTouchMode = true
            }
            val metadataScroll = ScrollView(activity).apply { isFillViewport = true; isVerticalScrollBarEnabled = false }
            val metadataContent = v5.column().apply { setPadding(0, 0, 0, dp(24)) }
            metadataScroll.addView(metadataContent)
            metadataRoot.addView(metadataScroll, LinearLayout.LayoutParams(-1, -1))
            metadataContent.addView(v5.iconButton(R.drawable.v5_back, "Volver a la receta") { metadataDialog.dismiss() },
                LinearLayout.LayoutParams(dp(44), dp(44)))
            v5.header(metadataContent, "Datos de la receta", "Agrupa los medicamentos de esta prescripción. Puedes completar lo que el OCR no leyó.", gapBelow = 24)
            val title = input(metadataContent, "Diagnóstico o referencia (opcional)", scan.prescription.titleDiagnosis,
                hintText = "Ej. Infección respiratoria")
            val doctor = input(metadataContent, "Médico que prescribe (opcional)", scan.prescription.doctorName,
                hintText = "Nombre del médico")
            val dateButton = v5.action(metadataContent, "Emitida · ${formatLocalDate(issueDate)}", R.drawable.v5_clock, cardColor, accent) {}
            dateButton.setOnClickListener {
                showDatePicker(issueDate) { issueDate = it; dateButton.text = "Emitida · ${formatLocalDate(issueDate)}" }
            }
            val validity = input(metadataContent, "Vigencia en días (opcional)", scan.prescription.validityDays?.toString().orEmpty(),
                hintText = "Ej. 7")
                .apply { inputType = InputType.TYPE_CLASS_NUMBER }
            val generalNotes = input(metadataContent, "Notas generales (opcional)", scan.notes,
                multiline = true, hintText = "Indicaciones globales del médico")
            val attachmentStatus = v5.text("Sin archivo adjunto", 13, muted)
            metadataContent.addView(attachmentStatus)
            v5.action(metadataContent, "Adjuntar foto o PDF (opcional)", fill = cardColor, fg = accent) {
                val picker = pickPrescriptionAttachment
                if (picker == null) toast("No se pudo abrir el selector de archivos.")
                else picker { uri ->
                    attachmentUri = uri?.toString()
                    attachmentStatus.text = if (uri == null) "Sin archivo adjunto" else "Archivo guardado en este teléfono."
                }
            }
            val error = v5.text("", 14, tz.onCriticalSurface, bold = true).apply { visibility = View.GONE }
            metadataContent.addView(error)
            v5.action(metadataContent, "Continuar con medicamentos", R.drawable.v5_check) {
                val days = validity.text.toString().trim().takeIf(String::isNotBlank)?.toIntOrNull()
                val validation = when {
                    title.text.length > 160 -> "El diagnóstico o referencia no puede superar 160 caracteres."
                    doctor.text.length > 120 -> "El nombre del médico no puede superar 120 caracteres."
                    validity.text.isNotBlank() && (days == null || days !in 1..3650) -> "La vigencia debe ser un número entre 1 y 3650 días."
                    generalNotes.text.length > 2_000 -> "Las notas generales superan 2000 caracteres."
                    else -> null
                }
                if (validation != null) {
                    error.text = validation
                    error.visibility = View.VISIBLE
                    return@action
                }
                val prescription = MedicationPrescription(
                    id = UUID.randomUUID().toString(), ownerUserId = ownerId,
                    titleDiagnosis = title.text.toString().trim(), doctorName = doctor.text.toString().trim(),
                    issueDate = issueDate, validityDays = days, attachmentUri = attachmentUri,
                    generalNotes = generalNotes.text.toString().trim(),
                )
                metadataDialog.dismiss()
                showMedicationForm(null, PrescriptionReview(scan, prescription))
            }
            metadataContent.addView(button("Cancelar", false) { metadataDialog.dismiss() })
            v5.showFullScreen(metadataDialog, metadataRoot)
        }

        fun showGuessReview(guess: MedicationLabelGuess, isLabel: Boolean = false, recognizedText: String = "") {
            val builder = AlertDialog.Builder(activity)
                .setTitle("Datos detectados")
                .setMessage(details(guess, isLabel) + "\n\nCompara cada campo con el envase o la receta antes de guardarlo.")
                .setNegativeButton(if (recognizedText.isBlank()) "Cancelar" else "Escanear otra vez") { _, _ ->
                    if (recognizedText.isNotBlank()) scanAgain()
                }
                .setPositiveButton("Usar estos datos") { _, _ ->
                    if (isLabel) {
                        applyGuess(guess.copy(dose = "", concentration = guess.concentration.ifBlank { guess.dose }))
                    } else {
                        applyGuess(guess)
                    }
                }
            if (recognizedText.isNotBlank()) {
                builder.setNeutralButton("Ver texto") { _, _ -> showRecognizedText(recognizedText) }
            }
            builder.show()
        }

        fun showPrescriptionReview(scan: MedicationScanResult) {
            val count = scan.entries.size
            val summary = scan.entries.joinToString("\n\n") { details(it) }
            val message = buildString {
                if (scan.prescription.titleDiagnosis.isNotBlank()) append("Referencia: ${scan.prescription.titleDiagnosis}\n\n")
                if (scan.prescription.doctorName.isNotBlank()) append("Médico: ${scan.prescription.doctorName}\n")
                if (scan.prescription.issueDate.isNotBlank()) append("Fecha: ${scan.prescription.issueDate}\n\n")
                if (count == 0) append("No se identificaron medicamentos. Puedes consultar el texto o intentar con otra imagen de la receta.")
                else append(summary)
                if (scan.notes.isNotBlank()) append("\n\nNotas generales\n${scan.notes}")
                if (count > 0) append("\n\nCompara los resultados con la receta antes de guardarlos.")
            }
            val builder = AlertDialog.Builder(activity)
                .setTitle(if (count == 0) "Revisar lectura" else AxTargetText.count(count, "medicamento") + " en la receta")
                .setMessage(message)
                .setNegativeButton("Cancelar", null)
            if (scan.recognizedText.isNotBlank()) {
                builder.setNeutralButton("Ver texto") { _, _ ->
                    showRecognizedText(scan.recognizedText)
                }
            }
            builder.setPositiveButton(if (count > 0) "Revisar registros" else "Intentar otra vez") { _, _ ->
                when {
                    count == 0 -> scanAgain()
                    existing != null -> AlertDialog.Builder(activity).setTitle("Elige el medicamento de este registro")
                        .setItems(scan.entries.map { it.name }.toTypedArray()) { _, index -> showGuessReview(scan.entries[index]) }
                        .setNegativeButton("Cancelar", null).show()
                    else -> {
                        dialog.dismiss()
                        showPrescriptionMetadata(scan)
                    }
                }
            }.show()
        }

        fun handleScanResult(document: MedicationDocument, result: MedicationScanResult?, error: String?) {
            if (!dialog.isShowing || (result == null && error == null)) return
            when {
                result != null && document == MedicationDocument.PRESCRIPTION &&
                    (result.entries.isNotEmpty() || result.notes.isNotBlank() || result.recognizedText.isNotBlank()) ->
                    showPrescriptionReview(result)
                result?.entries?.size == 1 -> showGuessReview(
                    result.entries.single(),
                    isLabel = document == MedicationDocument.LABEL,
                    recognizedText = result.recognizedText,
                )
                document == MedicationDocument.LABEL && result?.recognizedText?.isNotBlank() == true ->
                    AlertDialog.Builder(activity)
                        .setTitle("Revisa el texto detectado")
                        .setMessage("El teléfono leyó la imagen, pero no pudo identificar con seguridad el medicamento. Comprueba el nombre y la concentración antes de completar el registro.")
                        .setNegativeButton("Intentar otra vez") { _, _ -> scanAgain() }
                        .setNeutralButton("Ver texto") { _, _ -> showRecognizedText(result.recognizedText) }
                        .setPositiveButton("Escribir a mano", null)
                        .show()
                else -> AlertDialog.Builder(activity)
                    .setTitle("No se pudo leer la imagen")
                    .setMessage(error ?: "Usa una foto nítida y bien iluminada en la que se vea el texto completo.")
                    .setNegativeButton("Escribir a mano", null)
                    .setPositiveButton("Intentar otra vez") { _, _ -> scanAgain() }
                    .show()
            }
        }

        var document = MedicationDocument.LABEL
        fun showScanOptions() {
            val labelScannerValue = labelScanner ?: return
            val chooser = Dialog(activity)
            val panel = v5.column().apply {
                setPadding(dp(18), dp(14), dp(18), dp(14))
                background = GradientDrawable().apply { setColor(cardColor); cornerRadius = dp(24).toFloat(); setStroke(dp(1), outline) }
            }
            panel.addView(label("Escanear medicamento", ink, 22, true))
            gap(panel, 8)
            val documentOptions = v5.column()
            panel.addView(documentOptions)
            val tips = label("", muted, 13)
            panel.addView(tips)
            fun updateDocumentOptions() {
                documentOptions.removeAllViews()
                v5.segments(documentOptions, listOf("Caja o frasco", "Receta completa"), document.ordinal) { index ->
                    document = MedicationDocument.entries[index]
                    updateDocumentOptions()
                }
                tips.text = if (document == MedicationDocument.PRESCRIPTION) {
                    "La lectura se hace en este teléfono. Muestra la hoja completa, enfoca el texto y evita reflejos. Escanea una hoja a la vez."
                } else {
                    "La lectura se hace en este teléfono. Enfoca de cerca el nombre y la concentración; usa buena luz y evita reflejos."
                }
            }
            updateDocumentOptions()
            gap(panel, 8)
            gap(panel, 8)
            panel.addView(button("Tomar foto", true, R.drawable.ic_camera) {
                val selectedDocument = document
                chooser.dismiss()
                labelScannerValue.takePhoto(selectedDocument) { result, error -> handleScanResult(selectedDocument, result, error) }
            })
            gap(panel, 8)
            panel.addView(button("Elegir imagen", false) {
                val selectedDocument = document
                chooser.dismiss()
                labelScannerValue.pickFromGallery(selectedDocument) { result, error -> handleScanResult(selectedDocument, result, error) }
            })
            gap(panel, 6)
            panel.addView(button("Cancelar", false) { chooser.dismiss() })
            chooser.setContentView(ScrollView(activity).apply { addView(panel) })
            chooser.show()
            chooser.window?.apply {
                setBackgroundDrawableResource(android.R.color.transparent)
                setLayout((activity.resources.displayMetrics.widthPixels - dp(28)).coerceAtLeast(dp(280)), -2)
            }
        }
        scanAgain = ::showScanOptions

        fillReview()
        if (review == null && labelScanner != null) {
            val scan = v5.panel(scanSlot, tz.brandSoft, radius = 22, padding = 0, margin = 27)
            v5.row(scan, "Escanear caja o receta", "Lee el envase o los medicamentos de una receta", R.drawable.v5_camera,
                minHeight = 77, emphasis = true, titleColor = accent, action = ::showScanOptions)
        }
        val saveLabel = when {
            existing != null -> "Guardar cambios"
            review?.hasNext == true -> "Guardar y continuar"
            else -> "Guardar medicamento"
        }
        fun reviewNext() {
            if (review?.hasNext == true) showMedicationForm(null, review.copy(index = review.index + 1))
        }
        if (review != null) {
            v5.action(footer, "Omitir medicamento", fill = cardColor, fg = accent) {
                dialog.dismiss()
                reviewNext()
            }
        }
        lateinit var saveButton: Button
        saveButton = v5.action(footer, saveLabel, R.drawable.v5_check) {
            val buttonView = saveButton
            val chosenFrequency = frequency
            val interval = MedicationSchedulePolicy.intervalHours(chosenFrequency)
            val schedule = if (selectedTimes.isEmpty() && !active.isChecked) emptyList()
                else if (interval != null) MedicationSchedulePolicy.intervalTimes(anchor, interval).orEmpty()
                else selectedTimes.distinct().sorted()
            val stockValue = currentStock.text.toString().trim().takeIf(String::isNotBlank)?.toIntOrNull()
            val minimumValue = minimumStock.text.toString().trim().takeIf(String::isNotBlank)?.toIntOrNull()
            val validation = when {
                active.isChecked && waitingForFrequency -> "Selecciona la frecuencia indicada para activar los recordatorios."
                active.isChecked && waitingForFirstTime -> "Elige la fecha y hora de la primera toma."
                instructions.text.toString().trim().length > 500 -> "Las indicaciones superan los 500 caracteres. Revisa el texto antes de guardarlo."
                presentation.text.toString().trim().length > 80 -> "La presentación supera los 80 caracteres. Revisa el texto antes de guardarlo."
                currentStock.text.isNotBlank() && stockValue == null -> "Las existencias actuales deben ser un número entero."
                minimumStock.text.isNotBlank() && minimumValue == null -> "El mínimo de existencias debe ser un número entero."
                (stockValue != null && stockValue < 0) || (minimumValue != null && minimumValue < 0) -> "Las existencias no pueden ser menores que cero."
                minimumValue != null && stockValue == null -> "Agrega las existencias actuales antes de definir una alerta mínima."
                else -> MedicationSchedulePolicy.validate(name.text.toString(), dose.text.toString(), chosenFrequency,
                    schedule, selectedStart, selectedEnd, active.isChecked)
            }
            if (validation != null) {
                formError.text = validation
                formError.visibility = View.VISIBLE
                tz.announce(formError, validation)
                name.requestFocus()
                return@action
            }
            formError.visibility = View.GONE
            buttonView.isEnabled = false
            buttonView.text = "Guardando…"
            val saved = runCatching {
                review?.prescription?.let(repository::savePrescription)
                repository.createMedication(
                    ownerId = ownerId, name = name.text.toString(), dose = dose.text.toString(),
                    presentation = presentation.text.toString(), frequency = chosenFrequency.takeIf { schedule.isNotEmpty() }.orEmpty(),
                    times = schedule, startDate = selectedStart, endDate = selectedEnd, instructions = instructions.text.toString(),
                    isActive = existing?.isActive ?: true, shareWithCaregiver = shareWithCaregiver.isChecked, existing = existing,
                    activeIngredient = activeIngredient.text.toString(), concentration = concentration.text.toString(),
                    pharmaceuticalForm = pharmaceuticalForm.text.toString(), administrationRoute = administrationRoute.text.toString(),
                    amountPerDose = amountPerDose.text.toString(), ingestionInstructions = ingestionInstructions.text.toString(),
                    currentStock = stockValue, minimumStockAlert = minimumValue,
                    prescriptionId = review?.prescription?.id ?: existing?.prescriptionId,
                    remindersEnabled = active.isChecked,
                )
            }
            saved.onFailure {
                buttonView.isEnabled = true
                buttonView.text = saveLabel
                val message = it.message ?: "No se pudo guardar el medicamento."
                formError.text = message
                formError.visibility = View.VISIBLE
                tz.announce(formError, message)
            }
            saved.onSuccess { item ->
                if (existing != null) MedicationReminderScheduler.cancelMedication(activity, existing)
                if (item.isActive && item.remindersEnabled) MedicationReminderScheduler.scheduleMedication(activity, item)
                db.markOverdue(ownerId)
                SyncScheduler.enqueue(activity)
                dialog.dismiss()
                toast(if (ownerId.startsWith("local:")) "Medicamento guardado en este teléfono." else "Medicamento guardado. Se sincronizará con la cuenta.")
                if (review == null) rerender() else reviewNext()
            }
        }

        if (review != null) dialog.setOnDismissListener { rerender() }
        v5.showFullScreen(dialog, root)
    }

    private fun showDatePicker(initial: String, onSelected: (String) -> Unit) {
        val date = runCatching { LocalDate.parse(initial) }.getOrDefault(LocalDate.now())
        DatePickerDialog(activity, { _, year, month, day ->
            onSelected(LocalDate.of(year, month + 1, day).toString())
        }, date.year, date.monthValue - 1, date.dayOfMonth).show()
    }

    private fun confirmShareAll() {
        val privateCount = db.medications(ownerId).count { !it.shareWithCaregiver && !it.isDeleted }
        if (privateCount == 0) {
            toast("Todos tus medicamentos actuales ya están compartidos.")
        } else AlertDialog.Builder(activity)
            .setTitle("Compartir medicamentos")
            .setMessage("Tu cuidador/a vinculado/a podrá consultar ${AxTargetText.count(privateCount, "medicamento")}, sus horarios y el historial de tomas. Podrás dejar de compartir cada uno después al editarlo.")
            .setNegativeButton("Cancelar", null)
            .setPositiveButton("Compartir") { _, _ ->
                repository.shareAllWithCaregiver(ownerId)
                syncNow(silent = true)
                toast("Medicamentos marcados para compartir.")
                rerender()
            }.show()
    }

    private fun confirmDelete(medication: Medication) {
        AlertDialog.Builder(activity)
            .setTitle("Eliminar ${medication.name}?")
            .setMessage("Se cancelarán sus próximos recordatorios. El historial de tomas anteriores se conservará.")
            .setNegativeButton("Cancelar", null)
            .setPositiveButton("Eliminar") { _, _ ->
                MedicationReminderScheduler.cancelMedication(activity, medication)
                repository.deleteMedication(ownerId, medication.id)
                SyncScheduler.enqueue(activity)
                rerender()
            }.show()
    }

    private fun showDetails(medication: Medication) {
        val latest = db.intakes(ownerId, limit = 500).filter { it.medicationId == medication.id }.maxByOrNull { it.scheduledAtMillis }
        val prescription = medication.prescriptionId?.let { db.getPrescription(ownerId, it) }
        val message = buildString {
            if (medication.prescribedDose.isNotBlank()) append("Dosis indicada: ${medication.prescribedDose}\n")
            if (medication.activeIngredient.isNotBlank()) append("Principio activo: ${medication.activeIngredient}\n")
            if (medication.concentration.isNotBlank()) append("Concentración: ${medication.concentration}\n")
            if (medication.pharmaceuticalForm.isNotBlank()) append("Forma farmacéutica: ${medication.pharmaceuticalForm}\n")
            if (medication.administrationRoute.isNotBlank()) append("Vía de administración: ${medication.administrationRoute}\n")
            if (medication.amountPerDose.isNotBlank()) append("Cantidad por toma: ${medication.amountPerDose}\n")
            if (medication.ingestionInstructions.isNotBlank()) append("Con alimentos: ${medication.ingestionInstructions}\n")
            if (medication.presentation.isNotBlank()) append("Presentación: ${medication.presentation}\n")
            if (medication.frequency.isNotBlank()) append("Frecuencia: ${medication.frequency}\n")
            append("Horarios: ${medication.scheduleTimes.joinToString(" · ").ifBlank { "Sin horarios definidos" }}\n")
            append("Inicio: ${medication.startDate}\n")
            medication.endDate?.let { append("Fin: $it\n") }
            medication.currentStock?.let { append("Existencias: $it\n") }
            medication.minimumStockAlert?.let { append("Mínimo para alerta: $it\n") }
            if (medication.instructions.isNotBlank()) append("Instrucciones: ${medication.instructions}\n")
            prescription?.let {
                append("\nReceta: ${it.titleDiagnosis.ifBlank { "Sin título" }}\n")
                if (it.doctorName.isNotBlank()) append("Médico: ${it.doctorName}\n")
                append("Emitida: ${it.issueDate}\n")
                it.validityDays?.let { days -> append("Vigencia: $days días\n") }
                if (it.generalNotes.isNotBlank()) append("Notas generales: ${it.generalNotes}\n")
                if (it.attachmentUri != null) append("Receta adjunta guardada en este teléfono.\n")
            }
            append("Estado: ${if (medication.isActive && !medication.isDeleted) "activo" else "pausado o archivado"}\n")
            if (latest != null) append("Último horario registrado: ${formatDateTime(latest.scheduledAtMillis)} · ${displayStatus(latest)}")
        }
        AlertDialog.Builder(activity).setTitle(medication.name).setMessage(message).setPositiveButton("Listo", null).show()
    }

    private fun showHistory() {
        val all = visibleIntakes(limit = 500).filter { it.status != "cancelled" }
        val history = all.mapNotNull { intake ->
            val medication = db.getMedication(ownerId, intake.medicationId) ?: return@mapNotNull null
            Triple(intake, medication.name, displayStatus(intake))
        }
        val content = LinearLayout(activity).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(18), dp(8), dp(18), dp(8)) }
        if (history.isEmpty()) content.addView(label("Aún no hay tomas en el historial.", muted, 15))
        history.forEach { (intake, name, status) ->
            content.addView(label("${formatDateTime(intake.scheduledAtMillis)} · $name", ink, 16, true))
            content.addView(label("$status${intake.actionAtMillis?.let { " · acción ${formatTime(it)}" }.orEmpty()}", muted, 14))
            gap(content, 8)
        }
        AlertDialog.Builder(activity).setTitle("Historial de tomas")
            .setView(ScrollView(activity).apply { addView(content) })
            .setPositiveButton("Cerrar", null).show()
    }

    private fun actOnIntake(id: String, status: String) {
        val apply = {
            val ok = repository.acceptIntakeAction(id, status)
            if (ok && status == "snoozed") {
                val intake = db.getIntake(id)
                if (intake?.snoozedUntilMillis != null) MedicationReminderScheduler.scheduleSnooze(activity, id, intake.snoozedUntilMillis)
            }
            if (ok && status != "snoozed") MedicationReminderScheduler.cancelOverdueCheck(activity, id)
            if (ok) MedicationReminderReceiver.dismissNotification(activity, id)
            if (!ok) toast("Esta toma ya tiene un estado registrado.")
            rerender()
            if (ok && status == "taken") offerIntervalRealign(id)
        }
        if (status == "taken") AlertDialog.Builder(activity).setTitle("¿Confirmar esta toma como realizada?")
            .setMessage("La acción se guardará en el historial con tu nombre para saber quién la registró.")
            .setNegativeButton("Volver", null).setPositiveButton("Sí, marcar tomada") { _, _ -> apply() }.show()
        else if (status == "skipped") AlertDialog.Builder(activity).setTitle("¿Registrar esta toma como omitida?")
            .setMessage("La acción se guardará en el historial con tu nombre para saber quién la registró.")
            .setNegativeButton("Volver", null).setPositiveButton("Registrar") { _, _ -> apply() }.show()
        else apply()
    }

    /**
     * Cuando una toma se registra lejos de la hora prevista, los intervalos fijos dejan de
     * coincidir con la administración real. Se propone mover los próximos avisos, nunca se hace solo.
     */
    private fun offerIntervalRealign(intakeId: String) {
        if (readOnly) return
        val intake = db.getIntake(intakeId) ?: return
        val medication = db.getMedication(ownerId, intake.medicationId) ?: return
        val hours = MedicationSchedulePolicy.intervalHours(medication.frequency) ?: return
        val actual = intake.actionAtMillis ?: return
        if (kotlin.math.abs(actual - intake.scheduledAtMillis) < INTERVAL_REALIGN_MIN_MS) return
        val anchor = formatTime(actual)
        if (anchor in medication.scheduleTimes) return
        val newTimes = MedicationSchedulePolicy.intervalTimes(anchor, hours) ?: return
        AlertDialog.Builder(activity)
            .setTitle("¿Ajustar los próximos avisos?")
            .setMessage(
                "Registraste ${medication.name} a las $anchor y el recordatorio era a las ${formatTime(intake.scheduledAtMillis)}. " +
                    "Si ajustas, los avisos se repetirán cada $hours horas desde las $anchor: ${newTimes.joinToString(" · ")}.\n\n" +
                    "Solo cambia los recordatorios de la app; la indicación médica sigue igual.",
            )
            .setNegativeButton("Mantener horario", null)
            .setPositiveButton("Ajustar avisos") { _, _ -> realignSchedule(medication, newTimes) }
            .show()
    }

    private fun realignSchedule(medication: Medication, newTimes: List<String>) {
        val saved = runCatching {
            repository.createMedication(
                ownerId, medication.name, medication.prescribedDose, medication.presentation, medication.frequency,
                newTimes, medication.startDate, medication.endDate, medication.instructions,
                medication.isActive, medication.shareWithCaregiver, existing = medication,
            )
        }
        saved.onFailure { failure ->
            val message = failure.message ?: "No se pudo ajustar el horario."
            toast(message)
            parent?.let { tz.announce(it, message) }
        }
        saved.onSuccess { updated ->
            MedicationReminderScheduler.cancelMedication(activity, medication)
            if (updated.isActive && updated.remindersEnabled) MedicationReminderScheduler.scheduleMedication(activity, updated)
            db.markOverdue(ownerId)
            SyncScheduler.enqueue(activity)
            toast("Próximos avisos desde las ${MedicationSchedulePolicy.intervalAnchor(updated.scheduleTimes)}.")
            rerender()
        }
    }

    private fun syncNow(silent: Boolean = false) {
        if (readOnly && ownerId.isBlank()) return
        val sessionId = runCatching { EncryptedSessionStore(activity).read()?.userId }.getOrNull()
        if (sessionId.isNullOrBlank()) {
            syncState?.text = if (readOnly)
                "Sesión vencida: inicia sesión desde Ajustes para actualizar los medicamentos compartidos."
            else "Modo local: al iniciar sesión y recuperar Internet podrás sincronizar."
            return
        }
        syncState?.text = "Sincronizando de forma segura…"
        syncExecutor.execute {
            val result = runCatching { repository.synchronize(ownerId, readOnly) }
            activity.runOnUiThread {
                if (activity.isFinishing || activity.isDestroyed) return@runOnUiThread
                syncState?.text = when {
                    result.isSuccess && readOnly -> "Datos compartidos actualizados desde Supabase."
                    result.isSuccess -> if (db.syncPendingCount(ownerId) == 0) "Sincronizado con Supabase." else "Hay cambios locales pendientes de sincronizar."
                    result.exceptionOrNull() is BackendFailure && (result.exceptionOrNull() as BackendFailure).category == BackendFailure.Category.NETWORK -> "Sin Internet. Los medicamentos y recordatorios siguen guardados aquí."
                    else -> "No se pudo sincronizar: ${result.exceptionOrNull()?.message?.takeIf { it.isNotBlank() }?.take(140) ?: "revisa la conexión"}. Tus datos locales se conservaron."
                }
                if (!silent) toast(if (result.isSuccess) "Actualizado" else "Sincronización pendiente")
                rerender(keepSyncState = true)
            }
        }
    }

    private fun rerender(keepSyncState: Boolean = false) {
        val target = parent ?: return
        val previous = syncState?.text?.toString()
        // Rebuilding the list after an automatic sync used to throw the reader back to the top.
        val scroll = target.parent as? ScrollView
        val scrollY = scroll?.scrollY ?: 0
        target.removeAllViews()
        render(target)
        if (keepSyncState && !previous.isNullOrBlank()) syncState?.text = previous
        scroll?.post { scroll.scrollTo(0, scrollY) }
    }

    /**
     * A caregiver only ever sees medications explicitly shared by the linked person. Private
     * medications, their intakes and their adherence never leave the protected person's account.
     */
    private fun visibleMedications(includeDeleted: Boolean = true): List<Medication> =
        db.medications(ownerId).filter { medication ->
            (if (readOnly) repository.canReadSharedOwner(ownerId) else repository.canManageOwner(ownerId)) &&
            (includeDeleted || (!medication.isDeleted && medication.isActive)) &&
                (!readOnly || medication.shareWithCaregiver)
        }

    private fun visibleIntakes(fromMillis: Long? = null, toMillis: Long? = null, limit: Int = 500): List<MedicationIntake> {
        // Las tomas de un medicamento archivado/borrado no deben seguir apareciendo en "Hoy"
        // ni contar para la adherencia; solo se muestran las de medicamentos visibles.
        val sharedIds = visibleMedications(includeDeleted = false).mapTo(HashSet()) { it.id }
        val intakes = when {
            fromMillis != null && toMillis != null -> db.intakes(ownerId, fromMillis, toMillis)
            else -> db.intakes(ownerId, limit = limit)
        }
        return intakes.filter { it.medicationId in sharedIds }
    }

    private fun todayIntakes(): List<MedicationIntake> {
        val zone = ZoneId.systemDefault()
        val today = LocalDate.now(zone)
        val start = today.atStartOfDay(zone).toInstant().toEpochMilli()
        val end = today.plusDays(1).atStartOfDay(zone).toInstant().toEpochMilli()
        return visibleIntakes(start, end).filter { it.status != "cancelled" }.sortedBy { it.scheduledAtMillis }
    }

    private fun nextIntakes(): List<Pair<Medication, Long>> {
        val now = System.currentTimeMillis()
        return visibleMedications(includeDeleted = false).flatMap { medication ->
            medication.scheduleTimes.mapNotNull { time ->
                MedicationSchedulePolicy.nextOccurrence(medication, time, now, ZoneId.systemDefault())?.let { medication to it }
            }
        }.sortedBy { it.second }
    }

    private fun adherenceSummary(days: Int): MedicationAdherenceSummary {
        val now = System.currentTimeMillis()
        val from = now - days * 24L * 60L * 60L * 1000L
        val due = visibleIntakes(from, now + 1, limit = 2_000)
            .filter { it.status != "cancelled" && it.scheduledAtMillis <= now }
        return MedicationAdherenceSummary(
            scheduledDue = due.size,
            taken = due.count { it.status == "taken" },
            pending = due.count { it.status in setOf("pending", "snoozed") },
            omitted = due.count { it.status in setOf("skipped", "overdue") },
        )
    }

    private fun adherenceTone(summary: MedicationAdherenceSummary): AxTargetDesign.Tone =
        when {
            summary.scheduledDue == 0 -> AxTargetDesign.Tone.NEUTRAL
            (summary.percentage ?: 0) >= 80 -> AxTargetDesign.Tone.SUCCESS
            (summary.percentage ?: 0) >= 50 -> AxTargetDesign.Tone.WARNING
            else -> AxTargetDesign.Tone.DANGER
        }

    private fun adherenceToneLabel(summary: MedicationAdherenceSummary): String =
        when {
            summary.scheduledDue == 0 -> "Sin datos"
            (summary.percentage ?: 0) >= 80 -> "Buen seguimiento"
            (summary.percentage ?: 0) >= 50 -> "Seguimiento parcial"
            else -> "Requiere atención"
        }

    private fun doseLine(medication: Medication): String = listOf(
        medication.prescribedDose, medication.concentration, medication.pharmaceuticalForm, medication.presentation,
    ).filter(String::isNotBlank).distinct().joinToString(" · ").ifBlank { "Completa los detalles del medicamento" }

    private fun spokenTime(millis: Long): String = formatTime(millis).split(":")
        .let { parts -> "${parts.getOrNull(0)?.toIntOrNull() ?: 0}:${parts.getOrNull(1)?.toString()?.padStart(2, '0') ?: "00"}" }

    private fun spokenSchedule(times: List<String>): String =
        if (times.isEmpty()) "sin horarios" else times.joinToString(", ") { it.replace(':', ' ') }

    private fun displayStatus(intake: MedicationIntake): String {
        if (intake.status == "pending" && System.currentTimeMillis() - intake.scheduledAtMillis > MedicationDatabase.OVERDUE_AFTER_MS) return "Vencida · sin confirmar"
        return when (intake.status) {
            "pending" -> "Pendiente"
            "taken" -> "Tomada · confirmada"
            "skipped" -> "No tomada · confirmada"
            "overdue" -> "Vencida · sin confirmar"
            "snoozed" -> "Pospuesta · aviso pendiente"
            else -> "Estado: ${intake.status}"
        }
    }

    private fun requestExactAlarmPermission() {
        AlertDialog.Builder(activity).setTitle("Horarios precisos")
            .setMessage("Android puede exigir un permiso especial para avisar cerca de la hora indicada. Si no lo autorizas, AxTarget Care usará recordatorios aproximados.")
            .setNegativeButton("Seguir con avisos aproximados", null)
            .setPositiveButton("Abrir ajustes") { _, _ ->
                if (Build.VERSION.SDK_INT >= 31) runCatching {
                    activity.startActivity(Intent(Settings.ACTION_REQUEST_SCHEDULE_EXACT_ALARM, Uri.parse("package:${activity.packageName}")))
                }.onFailure { toast("Abre Ajustes de Android para permitir alarmas y recordatorios.") }
            }.show()
    }

    private fun isSimple() = tz.simple

    private fun input(
        parent: LinearLayout,
        title: String,
        value: String,
        multiline: Boolean = false,
        hintText: String? = null,
    ): EditText {
        val input = tz.field(
            parent,
            title,
            value,
            if (multiline) InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_MULTI_LINE
            else InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_CAP_SENTENCES,
            hintText = hintText,
        )
        if (multiline) {
            input.minLines = 2
            input.setSingleLine(false)
        }
        return input
    }

    private fun card(parent: LinearLayout) = tz.plainCard(parent)

    private fun label(value: String, color: Int = ink, size: Int = 16, bold: Boolean = false) =
        tz.text(value, size, bold, color)

    private fun button(title: String, primary: Boolean = true, iconRes: Int? = null, action: () -> Unit) =
        tz.button(title, primary, action, iconRes)

    private fun gap(parent: LinearLayout, height: Int) { tz.addGap(parent, height) }
    private fun formatTime(millis: Long) = SimpleDateFormat("HH:mm", Locale.getDefault()).format(Date(millis))
    private fun formatDateTime(millis: Long) = SimpleDateFormat("EEE d MMM · HH:mm", Locale("es", "MX")).format(Date(millis))
    private fun formatLocalDate(value: String): String = runCatching {
        LocalDate.parse(value).format(DateTimeFormatter.ofPattern("d 'de' MMM yyyy", Locale("es", "MX")))
    }.getOrDefault(value)
    private fun toast(message: String) = android.widget.Toast.makeText(activity, message, android.widget.Toast.LENGTH_LONG).show()
    private fun dp(value: Int) = tz.dp(value)

    companion object {
        private const val REQUEST_NOTIFICATIONS = 503
        private const val INTERVAL_REALIGN_MIN_MS = 20 * 60 * 1000L
        private val syncExecutor = Executors.newSingleThreadExecutor()
    }
}
