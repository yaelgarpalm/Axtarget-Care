package com.example.guardian_iot

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.time.Instant
import java.util.UUID

data class MedicationAdherenceSummary(
    val scheduledDue: Int,
    val taken: Int,
    val pending: Int,
    val omitted: Int,
) {
    val percentage: Int? get() = if (scheduledDue == 0) null else ((taken * 100.0) / scheduledDue).toInt()
}

/** Coordinates the offline SQLite source of truth with the authenticated Supabase session. */
class MedicationRepository(
    context: Context,
    private val backend: SupabaseBackend,
    private val store: AppStore = AppStore(context),
) {
    private val app = store.appContext
    val database = MedicationDatabase.getInstance(app)

    fun currentOwnerScope(): String {
        val userId = runCatching { EncryptedSessionStore(app).read()?.userId }.getOrNull()
        if (!userId.isNullOrBlank()) {
            if (store.ownerUserId()?.let { it != userId } == true) throw BackendFailure(BackendFailure.Category.SESSION)
            val localScope = localScope()
            val claimedBy = store.prefs.getString(LOCAL_DATA_CLAIM_PREF, "").orEmpty()
            if (claimedBy.isBlank()) {
                database.claimLocalData(localScope, userId)
                store.prefs.edit().putString(LOCAL_DATA_CLAIM_PREF, userId).apply()
            } else if (claimedBy == userId) database.claimLocalData(localScope, userId)
            return userId
        }
        return store.prefs.getString(LOCAL_DATA_CLAIM_PREF, "").orEmpty().ifBlank { localScope() }
    }

    fun localScope(): String = "local:${store.localDeviceId()}"

    /** Local authorization is re-evaluated on each action, including stale notification actions. */
    fun canManageOwner(ownerId: String): Boolean = synchronized(AccountStorage.lock) {
        AccountStorage.isCurrent(app) && store.role() == AppStore.ROLE_WEARER &&
            runCatching { ownerId == currentOwnerScope() }.getOrDefault(false)
    }

    fun canReadSharedOwner(ownerId: String): Boolean = synchronized(AccountStorage.lock) {
        val actor = EncryptedSessionStore(app).read()?.userId
        AccountStorage.isCurrent(app) && store.role() == AppStore.ROLE_CAREGIVER &&
            actor != null && actor == store.ownerUserId() && actor != ownerId &&
            ownerId.isNotBlank() && store.prefs.getString("caregiver_owner_id", "") == ownerId &&
            !store.prefs.getString("caregiver_link_id", "").isNullOrBlank()
    }

    fun canActOnIntake(intakeId: String): Boolean = synchronized(AccountStorage.lock) {
        val intake = database.getIntake(intakeId) ?: return false
        val medication = database.getMedication(intake.ownerUserId, intake.medicationId) ?: return false
        !medication.isDeleted && medication.isActive && (canManageOwner(intake.ownerUserId) ||
            (canReadSharedOwner(intake.ownerUserId) && medication.shareWithCaregiver))
    }

    fun createMedication(
        ownerId: String,
        name: String,
        dose: String,
        presentation: String,
        frequency: String,
        times: List<String>,
        startDate: String,
        endDate: String?,
        instructions: String,
        isActive: Boolean = true,
        shareWithCaregiver: Boolean = false,
        existing: Medication? = null,
        activeIngredient: String = existing?.activeIngredient.orEmpty(),
        concentration: String = existing?.concentration.orEmpty(),
        pharmaceuticalForm: String = existing?.pharmaceuticalForm.orEmpty(),
        administrationRoute: String = existing?.administrationRoute.orEmpty(),
        amountPerDose: String = existing?.amountPerDose.orEmpty(),
        ingestionInstructions: String = existing?.ingestionInstructions.orEmpty(),
        currentStock: Int? = existing?.currentStock,
        minimumStockAlert: Int? = existing?.minimumStockAlert,
        prescriptionId: String? = existing?.prescriptionId,
        remindersEnabled: Boolean = existing?.remindersEnabled ?: true,
    ): Medication = synchronized(AccountStorage.lock) {
        check(canManageOwner(ownerId)) { "Solo puedes editar los medicamentos de tu propia cuenta en modo persona protegida." }
        check(existing == null || existing.ownerUserId == ownerId && database.getMedication(ownerId, existing.id) != null) {
            "El medicamento no pertenece a esta cuenta."
        }
        MedicationSchedulePolicy.validate(name, dose, frequency, times, startDate, endDate, remindersEnabled)?.let { throw IllegalArgumentException(it) }
        if (presentation.length > 80 || activeIngredient.length > 120 || concentration.length > 80 ||
            pharmaceuticalForm.length > 80 || administrationRoute.length > 80 || amountPerDose.length > 80 ||
            ingestionInstructions.length > 500 || instructions.length > 500)
            throw IllegalArgumentException("Revisa los detalles: uno de los campos supera la longitud permitida.")
        if (currentStock != null && currentStock < 0 || minimumStockAlert != null && minimumStockAlert < 0)
            throw IllegalArgumentException("Las existencias no pueden ser menores que cero.")
        if (minimumStockAlert != null && currentStock == null)
            throw IllegalArgumentException("Agrega las existencias actuales antes de definir una alerta mínima.")
        if (database.medications(ownerId).any { it.id != existing?.id && !it.isDeleted && it.isActive &&
                name.isNotBlank() && it.name.equals(name.trim(), ignoreCase = true) && it.scheduleTimes == times.sorted() && times.isNotEmpty() })
            throw IllegalArgumentException("Ya hay un medicamento activo con ese nombre y horario. Revisa la lista antes de agregar otro.")
        val normalizedTimes = times.distinct().sorted()
        val now = System.currentTimeMillis()
        val item = Medication(
            id = existing?.id ?: UUID.randomUUID().toString(), ownerUserId = ownerId,
            name = name.trim(), prescribedDose = dose.trim(), presentation = presentation.trim().take(80),
            frequency = frequency.trim().take(80), scheduleTimes = normalizedTimes,
            startDate = startDate.trim(), endDate = endDate?.trim()?.takeIf(String::isNotBlank),
            instructions = instructions.trim().take(500), isActive = isActive, shareWithCaregiver = shareWithCaregiver,
            isDeleted = false, createdAtMillis = existing?.createdAtMillis ?: now, updatedAtMillis = now,
            activeIngredient = activeIngredient.trim().take(120), concentration = concentration.trim().take(80),
            pharmaceuticalForm = pharmaceuticalForm.trim().take(80), administrationRoute = administrationRoute.trim().take(80),
            amountPerDose = amountPerDose.trim().take(80), ingestionInstructions = ingestionInstructions.trim().take(500),
            currentStock = currentStock, minimumStockAlert = minimumStockAlert, prescriptionId = prescriptionId,
            remindersEnabled = remindersEnabled,
        )
        existing?.let { database.cancelFutureIntakes(it.id, now) }
        return database.saveMedication(item)
    }

    fun savePrescription(prescription: MedicationPrescription): MedicationPrescription = synchronized(AccountStorage.lock) {
        check(canManageOwner(prescription.ownerUserId)) { "Solo puedes guardar recetas de tu propia cuenta." }
        check(prescription.titleDiagnosis.length <= 160 && prescription.doctorName.length <= 120 &&
            prescription.generalNotes.length <= 2_000) { "Revisa los datos de la receta; hay texto demasiado largo." }
        val issueDate = runCatching { java.time.LocalDate.parse(prescription.issueDate) }.getOrNull()
            ?: throw IllegalArgumentException("Indica la fecha de emisión de la receta.")
        if (prescription.validityDays != null && prescription.validityDays !in 1..3650)
            throw IllegalArgumentException("La vigencia debe estar entre 1 y 3650 días.")
        check(database.getPrescription(prescription.ownerUserId, prescription.id) == null ||
            database.getPrescription(prescription.ownerUserId, prescription.id)?.ownerUserId == prescription.ownerUserId) {
            "La receta no pertenece a esta cuenta."
        }
        check(!issueDate.isAfter(java.time.LocalDate.now().plusDays(1))) { "La fecha de emisión no puede ser futura." }
        database.savePrescription(prescription)
    }

    fun deleteMedication(ownerId: String, medicationId: String): Medication? = synchronized(AccountStorage.lock) {
        check(canManageOwner(ownerId)) { "No puedes eliminar medicamentos de otra persona." }
        database.deleteMedication(ownerId, medicationId)
    }

    /** Counts only already-due schedules; future reminders never reduce adherence. */
    fun adherence(ownerId: String, fromMillis: Long, nowMillis: Long = System.currentTimeMillis()): MedicationAdherenceSummary {
        val due = database.intakes(ownerId, fromMillis, nowMillis + 1, limit = 2_000)
            .filter { it.status != "cancelled" && it.scheduledAtMillis <= nowMillis }
        return MedicationAdherenceSummary(
            scheduledDue = due.size,
            taken = due.count { it.status == "taken" },
            pending = due.count { it.status in setOf("pending", "snoozed") },
            omitted = due.count { it.status in setOf("skipped", "overdue") },
        )
    }

    /** Makes the existing medication list visible to the linked caregiver in one explicit action. */
    fun shareAllWithCaregiver(ownerId: String): Int = synchronized(AccountStorage.lock) {
        check(canManageOwner(ownerId)) { "Solo el propietario puede compartir sus medicamentos." }
        if (ownerId.isBlank() || ownerId.startsWith("local:")) return 0
        val privateItems = database.medications(ownerId).filterNot { it.shareWithCaregiver || it.isDeleted }
        privateItems.forEach { database.saveMedication(it.copy(shareWithCaregiver = true)) }
        if (privateItems.isNotEmpty()) SyncScheduler.enqueue(app, immediate = true)
        return privateItems.size
    }

    fun acceptIntakeAction(intakeId: String, status: String): Boolean = synchronized(AccountStorage.lock) {
        if (!AccountStorage.isCurrent(app)) return false
        if (!canActOnIntake(intakeId)) return false
        // Trazabilidad: quien confirma la toma (dueño o cuidador vinculado) se guarda con la acción.
        val actorId = EncryptedSessionStore(app).read()?.userId ?: store.ownerUserId()
        if (actorId != null && store.ownerUserId()?.let { it != actorId } == true) return false
        val snoozeUntil = if (status == "snoozed") System.currentTimeMillis() + SNOOZE_MS else null
        val accepted = database.recordAction(intakeId, status, System.currentTimeMillis(), snoozeUntil, actorId)
        if (accepted) SyncScheduler.enqueue(app)
        return accepted
    }

    /** Last-write-wins is explicit: pending local edits win; otherwise the newer updated_at wins. */
    fun synchronize(ownerId: String, readOnly: Boolean) {
        if (ownerId.isBlank() || ownerId.startsWith("local:")) return
        val session = backend.currentSession() ?: return
        if (!readOnly && session.userId != ownerId) throw BackendFailure(BackendFailure.Category.SESSION)
        val linkId = store.prefs.getString("caregiver_link_id", "").orEmpty()
        if (readOnly) {
            if (!canReadSharedOwner(ownerId)) throw BackendFailure(BackendFailure.Category.SESSION)
            // Refresh authorization before uploading cached actions. Network failure preserves the queue.
            val links = backend.linkedPeople()
            val authorized = (0 until links.length()).any { index ->
                links.optJSONObject(index)?.let {
                    it.optString("id") == linkId && it.optString("owner_user_id") == ownerId && it.optString("status") == "active"
                } == true
            }
            if (!authorized) {
                synchronized(AccountStorage.lock) {
                    if (store.prefs.getString("caregiver_link_id", "") == linkId) store.clearRemoteDerivedCaches()
                }
                throw BackendFailure(BackendFailure.Category.SESSION)
            }
        }
        if (!readOnly) {
            // Una fila mala (FK huérfana, CHECK, etc.) no debe bloquear el resto de la cola:
            // se marca su fallo y la corrida continúa con las demás.
            var pushFailure: BackendFailure? = null
            var missingRemoteTable = false
            database.pendingPrescriptions(ownerId).forEach { prescription ->
                try {
                    backend.upsertPrescription(prescription)
                    database.markPrescriptionSynced(prescription.id, prescription.updatedAtMillis)
                } catch (failure: BackendFailure) {
                    if (failure.status == 404) missingRemoteTable = true
                    else {
                        database.failPrescription(prescription.id)
                        if (pushFailure == null) pushFailure = failure
                    }
                }
            }
            database.pendingMedications(ownerId).filter { item ->
                item.prescriptionId == null || database.getPrescription(ownerId, item.prescriptionId)?.syncState == "synced"
            }.forEach { item ->
                try {
                    backend.upsertMedication(item)
                    database.markMedicationSynced(item.id, item.updatedAtMillis)
                } catch (failure: BackendFailure) {
                    if (failure.status == 404) missingRemoteTable = true
                    else {
                        database.failMedication(item.id)
                        if (pushFailure == null) pushFailure = failure
                    }
                }
            }
            database.pendingIntakes(ownerId).forEach { intake ->
                try {
                    backend.upsertMedicationIntake(intake)
                    database.markIntakeSynced(intake.id, intake.updatedAtMillis)
                } catch (failure: BackendFailure) {
                    if (failure.status == 404) missingRemoteTable = true
                    else {
                        database.failIntake(intake.id)
                        if (pushFailure == null) pushFailure = failure
                    }
                }
            }
            if (missingRemoteTable) {
                android.util.Log.w("MedicationSync", "Falta aplicar la migración de recetas y medicamentos antes de sincronizar.")
                throw BackendFailure(BackendFailure.Category.TEMPORARY, 404)
            }
            pushFailure?.let { throw it }
        }

        var caregiverPushFailure: BackendFailure? = null
        if (readOnly) {
            // El cuidador no crea ni edita medicamentos, pero sí puede confirmar tomas desde su
            // teléfono. Solo empuja las acciones que él mismo registró (actor = su sesión); el RLS
            // de medication_intakes exige actor_user_id = auth.uid() para el cuidador vinculado.
            // Conservamos el fallo hasta terminar la descarga; nunca se informa éxito parcial como total.
            database.pendingIntakes(ownerId).filter { it.actorUserId == session.userId &&
                database.getMedication(ownerId, it.medicationId)?.let { med -> med.shareWithCaregiver && !med.isDeleted } == true
            }.forEach { intake ->
                try {
                    backend.updateSharedMedicationIntake(intake)
                    database.markIntakeSynced(intake.id, intake.updatedAtMillis)
                } catch (failure: BackendFailure) {
                    database.failIntake(intake.id)
                    if (caregiverPushFailure == null) caregiverPushFailure = failure
                }
            }
        }

        RemoteSnapshot.download(
            medications = { RemoteSnapshot.parse(backend.medicationRecords(ownerId), ::parseMedication) },
            intakes = { RemoteSnapshot.parse(backend.medicationIntakeRecords(ownerId), ::parseIntake) },
            prescriptions = { RemoteSnapshot.parse(backend.prescriptionRecords(ownerId), ::parsePrescription) },
        ) { medications, intakes, prescriptions ->
            check(medications.all { it.ownerUserId == ownerId } && intakes.all { it.ownerUserId == ownerId }) {
                "La respuesta no corresponde a la persona solicitada."
            }
            check(prescriptions.all { it.ownerUserId == ownerId }) { "La receta descargada no corresponde a esta cuenta." }
            synchronized(AccountStorage.lock) {
                if (!AccountStorage.isCurrent(app) || (readOnly && (!canReadSharedOwner(ownerId) ||
                        store.prefs.getString("caregiver_link_id", "") != linkId))) throw BackendFailure(BackendFailure.Category.SESSION)
                database.applyRemoteSnapshot(ownerId, medications, intakes, prune = readOnly, prescriptions = prescriptions)
            }
        }
        caregiverPushFailure?.let { throw it }
        if (database.syncPendingCount(ownerId) > 0) throw BackendFailure(BackendFailure.Category.TEMPORARY)

    }

    fun applyNotificationAction(intakeId: String, status: String): Boolean = acceptIntakeAction(intakeId, status)

    private fun parseMedication(row: JSONObject): Medication? = runCatching {
        val times = row.optJSONArray("schedule_times") ?: JSONArray()
        val timeList = (0 until times.length()).map { times.optString(it).take(5) }.filter(String::isNotBlank)
        val id = row.optString("id")
        val owner = row.optString("owner_user_id")
        if (id.isBlank() || owner.isBlank()) return null
        Medication(
            id = id, ownerUserId = owner, name = row.optString("name"),
            prescribedDose = row.optString("prescribed_dose").takeUnless { it == "null" }.orEmpty(),
            presentation = row.optString("presentation"), frequency = row.optString("frequency"), scheduleTimes = timeList,
            startDate = row.optString("start_date"), endDate = row.optString("end_date").takeIf { !row.isNull("end_date") && it.isNotBlank() && it != "null" },
            instructions = row.optString("instructions"), isActive = row.optBoolean("is_active"),
            shareWithCaregiver = row.optBoolean("share_with_caregiver"), isDeleted = row.optBoolean("is_deleted"),
            createdAtMillis = row.optString("created_at").toEpochMillisOrNull() ?: System.currentTimeMillis(),
            updatedAtMillis = row.optString("updated_at").toEpochMillisOrNull() ?: System.currentTimeMillis(), syncState = "synced",
            activeIngredient = row.optString("active_ingredient"), concentration = row.optString("concentration"),
            pharmaceuticalForm = row.optString("pharmaceutical_form"), administrationRoute = row.optString("administration_route"),
            amountPerDose = row.optString("amount_per_dose"), ingestionInstructions = row.optString("ingestion_instructions"),
            currentStock = if (row.isNull("current_stock")) null else row.optInt("current_stock"),
            minimumStockAlert = if (row.isNull("minimum_stock_alert")) null else row.optInt("minimum_stock_alert"),
            prescriptionId = row.optString("prescription_id").takeIf { it.isNotBlank() && it != "null" },
            remindersEnabled = row.optBoolean("reminders_enabled", true),
        )
    }.getOrNull()

    private fun parsePrescription(row: JSONObject): MedicationPrescription? = runCatching {
        val id = row.optString("id")
        val owner = row.optString("owner_user_id")
        val issueDate = row.optString("issue_date")
        if (id.isBlank() || owner.isBlank() || issueDate.isBlank()) return null
        MedicationPrescription(
            id = id, ownerUserId = owner, titleDiagnosis = row.optString("title_diagnosis"),
            doctorName = row.optString("doctor_name"), issueDate = issueDate,
            validityDays = if (row.isNull("validity_days")) null else row.optInt("validity_days"),
            generalNotes = row.optString("general_notes"),
            createdAtMillis = row.optString("created_at").toEpochMillisOrNull() ?: System.currentTimeMillis(),
            updatedAtMillis = row.optString("updated_at").toEpochMillisOrNull() ?: System.currentTimeMillis(),
            syncState = "synced",
        )
    }.getOrNull()

    private fun parseIntake(row: JSONObject): MedicationIntake? = runCatching {
        val id = row.optString("id")
        val medicationId = row.optString("medication_id")
        val owner = row.optString("owner_user_id")
        if (id.isBlank() || medicationId.isBlank() || owner.isBlank()) return null
        MedicationIntake(
            id = id, medicationId = medicationId, ownerUserId = owner,
            scheduleInstanceId = row.optString("schedule_instance_id"),
            scheduledAtMillis = row.optString("scheduled_at").toEpochMillisOrNull() ?: return null,
            actionAtMillis = row.optString("action_at").toEpochMillisOrNull(), status = row.optString("status"),
            snoozedUntilMillis = row.optString("snoozed_until").toEpochMillisOrNull(), snoozeCount = row.optInt("snooze_count"),
            createdAtMillis = row.optString("created_at").toEpochMillisOrNull() ?: System.currentTimeMillis(),
            updatedAtMillis = row.optString("updated_at").toEpochMillisOrNull() ?: System.currentTimeMillis(), syncState = "synced",
            actorUserId = row.optString("actor_user_id").takeIf { !row.isNull("actor_user_id") && it.isNotBlank() && it != "null" },
        )
    }.getOrNull()

    companion object {
        const val SNOOZE_MS = 10 * 60 * 1000L
        private const val LOCAL_DATA_CLAIM_PREF = "medication_local_data_claimed_by"
    }
}
