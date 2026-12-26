package com.axtarget.care

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Verifica el contrato binario del protocolo BLE v2, byte a byte. */
class BleProtocolTest {

    private fun statusPacket(): ByteArray = ByteBuffer.allocate(20).order(ByteOrder.LITTLE_ENDIAN).apply {
        put(1); put(0); put(0)
        put((BleProtocol.FLAG_MONITORING or BleProtocol.FLAG_VOICE_ENABLED or BleProtocol.FLAG_IMU_OK).toByte())
        put(87)
        putShort(3980)
        put(BleProtocol.STATE_MONITORING.toByte())
        put(92)
        putInt(3600)
        putInt(3)
    }.array()

    @Test
    fun `decodifica estado con bateria y contador little endian`() {
        val status = BleProtocol.parseStatus(statusPacket())
        assertNotNull(status)
        requireNotNull(status)
        assertEquals("1.0.0", status.version)
        assertEquals(87, status.batteryPercent)
        assertEquals(3980, status.batteryMv)
        assertEquals(3600L, status.uptimeSeconds)
        assertEquals(3L, status.fallCount)
        assertEquals(BleProtocol.STATE_MONITORING, status.state)
        assertTrue(status.monitoring)
        assertTrue(status.voiceEnabled)
        assertTrue(status.imuOk)
        assertTrue(!status.fallEnabled)
    }

    @Test
    fun `rechaza paquetes cortos`() {
        assertNull(BleProtocol.parseStatus(ByteArray(19)))
        assertNull(BleProtocol.parseVitals(ByteArray(11)))
        assertNull(BleProtocol.parseEvent(ByteArray(15)))
    }

    @Test
    fun `decodifica vitales con marca de tiempo`() {
        val bytes = ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN).apply {
            putShort(72); put(97); put(80); put(0x03); put(0)
            putInt(1730000000)
        }.array()
        val vitals = BleProtocol.parseVitals(bytes)
        assertNotNull(vitals)
        requireNotNull(vitals)
        assertEquals(72, vitals.bpm)
        assertEquals(97, vitals.spo2)
        assertEquals(80, vitals.quality)
        assertTrue(vitals.fingerDetected)
        assertTrue(vitals.valid)
        assertEquals(1730000000L, vitals.epochSeconds)
    }

    @Test
    fun `decodifica evento de voz con confianza`() {
        val bytes = ByteBuffer.allocate(16).order(ByteOrder.LITTLE_ENDIAN).apply {
            put(BleProtocol.EVENT_VOICE_HELP.toByte()); put(0)
            putInt(0x01020304)
            putInt(1730000123)
            putShort(912); putShort(0); put(0); put(0)
        }.array()
        val event = BleProtocol.parseEvent(bytes)
        assertNotNull(event)
        requireNotNull(event)
        assertEquals(BleProtocol.EVENT_VOICE_HELP, event.type)
        assertEquals(0x01020304L, event.id)
        assertEquals(912, event.confidence)
        assertEquals(1730000123L, event.epochSeconds)
        assertEquals("Solicitud de ayuda por voz", event.name)
    }

    @Test
    fun `configuracion ocupa 16 bytes con zona horaria con signo`() {
        val packet = BleProtocol.configPacket(
            brightness = 70,
            volume = 55,
            voiceEnabled = true,
            fallEnabled = true,
            voiceThreshold = 80,
            tzOffsetMinutes = -360,
        )
        assertEquals(16, packet.size)
        assertEquals(70.toByte(), packet[0])
        assertEquals(55.toByte(), packet[1])
        assertEquals(0x03.toByte(), packet[2])
        assertEquals(80.toByte(), packet[3])
        assertEquals((-360).toShort(), ByteBuffer.wrap(packet, 4, 2).order(ByteOrder.LITTLE_ENDIAN).short)
    }

    @Test
    fun `decodifica configuracion leida de la pulsera`() {
        val packet = BleProtocol.configPacket(
            brightness = 65,
            volume = 40,
            voiceEnabled = true,
            fallEnabled = false,
            voiceThreshold = 75,
            tzOffsetMinutes = 360,
        )
        val config = BleProtocol.parseConfig(packet)
        assertNotNull(config)
        requireNotNull(config)
        assertEquals(65, config.brightness)
        assertEquals(40, config.volume)
        assertTrue(config.voiceEnabled)
        assertTrue(!config.fallEnabled)
        assertEquals(75, config.voiceThreshold)
        assertEquals(360, config.tzOffsetMinutes)
        assertNull(BleProtocol.parseConfig(ByteArray(5)))
    }

    @Test
    fun `acuse y hora son little endian`() {
        val ack = BleProtocol.ackPacket(0xDEADBEEF)
        assertEquals(4, ack.size)
        assertEquals(0xDEADBEEF.toInt(), ByteBuffer.wrap(ack).order(ByteOrder.LITTLE_ENDIAN).int)

        val time = BleProtocol.timePacket(1730000000123L)
        assertEquals(8, time.size)
        assertEquals(1730000000123L, ByteBuffer.wrap(time).order(ByteOrder.LITTLE_ENDIAN).long)
    }

    @Test
    fun `credenciales wifi usan salto de linea`() {
        val bytes = BleProtocol.netCredentials("Casa", "clave123")
        assertEquals("Casa\nclave123", bytes.toString(Charsets.UTF_8))
    }

    @Test
    fun `etiquetas de estado en espanol`() {
        assertEquals("En vigilancia", BleProtocol.statusLabel(BleProtocol.STATE_MONITORING))
        assertEquals("Alerta de caída", BleProtocol.statusLabel(BleProtocol.STATE_FALL_ALERT))
        assertEquals("Caída detectada", BleProtocol.eventName(BleProtocol.EVENT_FALL))
    }
}
