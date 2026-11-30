package com.axtarget.care

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class AxTargetNavigationPolicyTest {
    @Test fun secondaryRoutesReturnThroughTheActualNavigationPath() {
        val history = AxTargetNavigationHistory()
        history.record(AxTargetTabs.HOME, AxTargetTabs.SETTINGS, destinationIsSecondary = true)
        history.record(AxTargetTabs.SETTINGS, AxTargetTabs.PROFILE, destinationIsSecondary = true)
        assertEquals(AxTargetTabs.SETTINGS, history.back())
        assertEquals(AxTargetTabs.HOME, history.back())
        assertEquals(null, history.back())
    }

    @Test fun selectingPrimaryDestinationClearsSecondaryHistoryAndRestoresSavedRoutes() {
        val history = AxTargetNavigationHistory()
        history.record(AxTargetTabs.HOME, AxTargetTabs.DEVICE, destinationIsSecondary = true)
        val restored = AxTargetNavigationHistory().apply { restore(history.snapshot()) }
        assertEquals(AxTargetTabs.HOME, restored.back())
        restored.record(AxTargetTabs.HOME, AxTargetTabs.SETTINGS, destinationIsSecondary = true)
        restored.record(AxTargetTabs.SETTINGS, AxTargetTabs.ACTIVITY, destinationIsSecondary = false)
        assertEquals(null, restored.back())
    }

    @Test fun caregiverPrimaryDestinationsAreHomeAlertsHealthAndSupervision() {
        val items = AxTargetNavigationPolicy.items(AxTargetRole.CAREGIVER)
        assertEquals(listOf("Inicio", "Alertas", "Salud", "Supervisión"), items.map { it.label })
        assertEquals(listOf(AxTargetTabs.HOME, AxTargetTabs.ACTIVITY, AxTargetTabs.MEDICATIONS, AxTargetTabs.SUPERVISION), items.map { it.targetTab })
    }

    @Test fun wearerNavigationStaysInsideWearerScreens() {
        val items = AxTargetNavigationPolicy.items(AxTargetRole.WEARER)
        assertEquals(listOf("Inicio", "Alertas", "Salud", "Supervisión"), items.map { it.label })
        assertTrue(items.none { it.targetTab == AxTargetTabs.CAMERA || it.targetTab == AxTargetTabs.CONTACTS })
    }

    @Test fun cameraPrimaryDestinationsStayInsideCameraRole() {
        val items = AxTargetNavigationPolicy.items(AxTargetRole.CAMERA)
        assertEquals(listOf("Inicio", "Alertas", "Vincular", "Ajustes"), items.map { it.label })
        assertEquals(AxTargetTabs.HOME, items.first().targetTab)
        assertTrue(items.none { it.targetTab == AxTargetTabs.CAMERA })
    }

    @Test fun secondaryScreensKeepNavigationAvailableWithoutSelectingAFalsePrimaryDestination() {
        assertEquals(2, AxTargetNavigationPolicy.selectedIndex(AxTargetRole.WEARER, AxTargetTabs.MEDICATIONS))
        assertEquals(-1, AxTargetNavigationPolicy.selectedIndex(AxTargetRole.CAREGIVER, AxTargetTabs.CONTACTS))
        assertEquals(2, AxTargetNavigationPolicy.selectedIndex(AxTargetRole.CAREGIVER, AxTargetTabs.MEDICATIONS))
        assertEquals(0, AxTargetNavigationPolicy.selectedIndex(AxTargetRole.CAMERA, AxTargetTabs.CAMERA))
    }

    @Test fun everyRoleHasExactlyFourDistinctPrimaryDestinations() {
        AxTargetRole.values().forEach { role ->
            val items = AxTargetNavigationPolicy.items(role)
            assertEquals(4, items.size)
            assertEquals(4, items.map { it.key }.distinct().size)
            assertTrue(items.all { it.label.isNotBlank() })
            assertTrue(items.all { it.targetTab >= 0 })
        }
    }

    @Test fun linkCopyDistinguishesNoLinkFromActiveButStaleLink() {
        assertEquals("Sin vínculo activo", AxTargetStatusCopy.link(false, "").title)
        val stale = AxTargetStatusCopy.link(true, "Elena", now = 10_000_000L, linkedAtMillis = 0L)
        assertEquals(AxTargetTone.POSITIVE, stale.tone)
        assertTrue(stale.title.contains("Elena"))
        assertTrue(AxTargetStatusCopy.link(true, "Elena", 9_000_000L, 10_000_000L).detail.contains("hace 16 min"))
    }

    @Test fun deviceCopyNeverClaimsConnectionFromRegistrationAlone() {
        val registered = AxTargetStatusCopy.device(DeviceConnectionState.REGISTERED, null, now = 10_000L)
        assertEquals(AxTargetTone.NEUTRAL, registered.tone)
        assertTrue(registered.title.contains("sin conexión confirmada"))
        val stale = AxTargetStatusCopy.device(DeviceConnectionState.NO_RECENT_DATA, 0L, now = 100_000_000L)
        assertEquals(AxTargetTone.WARNING, stale.tone)
        assertTrue(stale.detail.contains("sin datos"))
    }

    @Test fun syncCopySeparatesOfflineLocalPendingAndFailedStates() {
        assertEquals("Modo local", AxTargetStatusCopy.sync(0, 0, online = true, signedIn = false).title)
        assertEquals("Sin Internet", AxTargetStatusCopy.sync(3, 0, online = false, signedIn = true).title)
        assertEquals("Sincronización con error", AxTargetStatusCopy.sync(3, 1, online = true, signedIn = true).title)
        assertEquals("Pendiente de sincronizar", AxTargetStatusCopy.sync(3, 0, online = true, signedIn = true).title)
        assertEquals("Sin pendientes locales", AxTargetStatusCopy.sync(0, 0, online = true, signedIn = true).title)
    }

    @Test fun countsUseNaturalSingularAndPlural() {
        assertEquals("1 alerta", AxTargetText.count(1, "alerta"))
        assertEquals("3 alertas", AxTargetText.count(3, "alerta"))
        assertEquals("1 evento", AxTargetText.count(1, "evento"))
        assertEquals("0 eventos", AxTargetText.count(0, "evento"))
    }

    @Test fun freshnessIsHumanReadableAndNeverInventsData() {
        assertEquals("hace menos de un minuto", AxTargetStatusCopy.freshness(59_000L))
        assertEquals("hace 5 min", AxTargetStatusCopy.freshness(5 * 60_000L))
        assertEquals("hace 3 h", AxTargetStatusCopy.freshness(3 * 3_600_000L))
        assertEquals("hace más de un día", AxTargetStatusCopy.freshness(2 * 86_400_000L))
    }

    @Test fun technicalCodesAreTranslatedForPeople() {
        assertEquals("Cámara", AxTargetStatusCopy.source("camera_ai"))
        assertEquals("Sensores del teléfono", AxTargetStatusCopy.source("Phone accelerometer"))
        assertEquals("Sistema", AxTargetStatusCopy.source("other"))
        assertEquals("Posible caída", AxTargetStatusCopy.classification("possible_fall"))
        assertEquals("Alerta cancelada", AxTargetStatusCopy.classification("cancelled"))
        assertEquals("Sin confirmar", AxTargetStatusCopy.confirmation("pending"))
        assertEquals("Cancelada", AxTargetStatusCopy.confirmation("cancelled"))
        assertEquals("Tomada · confirmada", AxTargetStatusCopy.medicationStatus("taken"))
    }

    @Test fun backendTimestampsWithNumericOffsetsAreParsed() {
        val utc = AxTargetStatusCopy.timestampMillis("2026-10-26T01:43:32.164Z")
        assertTrue(utc > 0L)
        assertEquals(utc, AxTargetStatusCopy.timestampMillis("2026-10-26T01:43:32.164+00:00"))
        assertEquals(utc + 6 * 3_600_000L, AxTargetStatusCopy.timestampMillis("2026-10-26T01:43:32.164-06:00"))
        assertEquals(0L, AxTargetStatusCopy.timestampMillis(""))
        assertEquals(0L, AxTargetStatusCopy.timestampMillis("null"))
        assertEquals(0L, AxTargetStatusCopy.timestampMillis("fecha desconocida"))
    }

    @Test fun vitalsCopyDoesNotShowPlaceholdersAsRealMeasurements() {
        val noReading = AxTargetStatusCopy.vitals(false, 0L, connected = false)
        assertEquals("Sin lecturas", noReading.title)
        assertTrue(noReading.detail.contains("No se muestran valores de ejemplo"))
    }
}
