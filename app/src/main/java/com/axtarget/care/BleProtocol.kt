package com.axtarget.care

import org.json.JSONObject
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.UUID

/**
 * Protocolo BLE de AxTarget Care.
 *
 * El servicio heredado (6b9f0001…) es idéntico al del UNO Q: pulso u16, SpO₂ u8
 * y contador de caídas u32, todos little-endian. El servicio extendido
 * (6b9f0010…) añade estado, constantes vitales, eventos con acuse, configuración,
 * hora, comandos, información y red. Documentado en docs/esp32s3/04-protocolo-ble.md.
 */
internal object BleProtocol {
    val LEGACY_SERVICE: UUID = UUID.fromString("6b9f0001-6e2a-4f72-a11d-545a696e6461")
    val LEGACY_BPM: UUID = UUID.fromString("6b9f0002-6e2a-4f72-a11d-545a696e6461")
    val LEGACY_SPO2: UUID = UUID.fromString("6b9f0003-6e2a-4f72-a11d-545a696e6461")
    val LEGACY_FALLS: UUID = UUID.fromString("6b9f0004-6e2a-4f72-a11d-545a696e6461")

    val EXT_SERVICE: UUID = UUID.fromString("6b9f0010-6e2a-4f72-a11d-545a696e6461")
    val EXT_STATUS: UUID = UUID.fromString("6b9f0011-6e2a-4f72-a11d-545a696e6461")
    val EXT_VITALS: UUID = UUID.fromString("6b9f0012-6e2a-4f72-a11d-545a696e6461")
    val EXT_EVENTS: UUID = UUID.fromString("6b9f0013-6e2a-4f72-a11d-545a696e6461")
    val EXT_ACK: UUID = UUID.fromString("6b9f0014-6e2a-4f72-a11d-545a696e6461")
    val EXT_CONFIG: UUID = UUID.fromString("6b9f0015-6e2a-4f72-a11d-545a696e6461")
    val EXT_TIME: UUID = UUID.fromString("6b9f0016-6e2a-4f72-a11d-545a696e6461")
    val EXT_COMMAND: UUID = UUID.fromString("6b9f0017-6e2a-4f72-a11d-545a696e6461")
    val EXT_INFO: UUID = UUID.fromString("6b9f0018-6e2a-4f72-a11d-545a696e6461")
    val EXT_NET: UUID = UUID.fromString("6b9f0019-6e2a-4f72-a11d-545a696e6461")

    val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

    const val STATE_IDLE = 0
    const val STATE_MONITORING = 1
    const val STATE_FALL_ALERT = 2
    const val STATE_HELP_ALERT = 3
    const val STATE_ERROR = 4

    const val FLAG_MONITORING = 1 shl 0
    const val FLAG_FALL_ENABLED = 1 shl 1
    const val FLAG_VOICE_ENABLED = 1 shl 2
    const val FLAG_MAX_OK = 1 shl 3
    const val FLAG_IMU_OK = 1 shl 4
    const val FLAG_CHARGING = 1 shl 5
    const val FLAG_SECURED = 1 shl 6
    const val FLAG_MODEL_LOADED = 1 shl 7

    const val CMD_START_MONITORING = 1
    const val CMD_STOP_MONITORING = 2
    const val CMD_CANCEL_ALERT = 3
    const val CMD_CLEAR_EVENTS = 4
    const val CMD_CALIBRATE_IMU = 5

    const val EVENT_FALL = 1
    const val EVENT_VOICE_HELP = 2
    const val EVENT_MANUAL_HELP = 3
    const val EVENT_FALL_CANCELLED = 4
    const val EVENT_SYSTEM = 5

    data class Status(
        val version: String,
        val flags: Int,
        val batteryPercent: Int,
        val batteryMv: Int,
        val state: Int,
        val quality: Int,
        val uptimeSeconds: Long,
        val fallCount: Long,
    ) {
        val monitoring: Boolean get() = flags and FLAG_MONITORING != 0
        val fallEnabled: Boolean get() = flags and FLAG_FALL_ENABLED != 0
        val voiceEnabled: Boolean get() = flags and FLAG_VOICE_ENABLED != 0
        val sensorOk: Boolean get() = flags and FLAG_MAX_OK != 0
        val imuOk: Boolean get() = flags and FLAG_IMU_OK != 0
        val secured: Boolean get() = flags and FLAG_SECURED != 0
        val modelLoaded: Boolean get() = flags and FLAG_MODEL_LOADED != 0
    }

    data class Vitals(
        val bpm: Int,
        val spo2: Int,
        val quality: Int,
        val flags: Int,
        val epochSeconds: Long,
    ) {
        val fingerDetected: Boolean get() = flags and 0x01 != 0
        val valid: Boolean get() = flags and 0x02 != 0
    }

    data class Event(
        val type: Int,
        val flags: Int,
        val id: Long,
        val epochSeconds: Long,
        val confidence: Int,
        val peakMg: Int,
        val rotationDeg: Int,
    ) {
        val acknowledged: Boolean get() = flags and 0x01 != 0
        val name: String get() = eventName(type)
    }

    data class NetInfo(val fingerprint: String, val ip: String, val apMode: Boolean, val token: String)

    data class Config(
        val brightness: Int,
        val volume: Int,
        val voiceEnabled: Boolean,
        val fallEnabled: Boolean,
        val voiceThreshold: Int,
        val tzOffsetMinutes: Int,
    )

    fun parseStatus(bytes: ByteArray): Status? {
        if (bytes.size < 20) return null
        val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val major = b.get(0).toInt() and 0xFF
        val minor = b.get(1).toInt() and 0xFF
        val patch = b.get(2).toInt() and 0xFF
        val flags = b.get(3).toInt() and 0xFF
        val battery = b.get(4).toInt() and 0xFF
        val mv = b.getShort(5).toInt() and 0xFFFF
        val state = b.get(7).toInt() and 0xFF
        val quality = b.get(8).toInt() and 0xFF
        val uptime = b.getInt(9).toLong() and 0xFFFF_FFFFL
        val falls = b.getInt(13).toLong() and 0xFFFF_FFFFL
        return Status("$major.$minor.$patch", flags, battery, mv, state, quality, uptime, falls)
    }

    fun parseVitals(bytes: ByteArray): Vitals? {
        if (bytes.size < 12) return null
        val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val bpm = b.getShort(0).toInt() and 0xFFFF
        val spo2 = b.get(2).toInt() and 0xFF
        val quality = b.get(3).toInt() and 0xFF
        val flags = b.get(4).toInt() and 0xFF
        // Época en segundos (u32) desde el offset 6; los dos últimos bytes quedan reservados.
        val epoch = b.getInt(6).toLong() and 0xFFFF_FFFFL
        return Vitals(bpm, spo2, quality, flags, epoch)
    }

    fun parseEvent(bytes: ByteArray): Event? {
        if (bytes.size < 16) return null
        val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val type = b.get(0).toInt() and 0xFF
        val flags = b.get(1).toInt() and 0xFF
        val id = b.getInt(2).toLong() and 0xFFFF_FFFFL
        val epoch = b.getInt(6).toLong() and 0xFFFF_FFFFL
        val confidence = b.getShort(10).toInt() and 0xFFFF
        val peak = b.getShort(12).toInt() and 0xFFFF
        val rotation = b.get(14).toInt() and 0xFF
        return Event(type, flags, id, epoch, confidence, peak, rotation)
    }

    fun parseNetInfo(text: String): NetInfo? = runCatching {
        val json = JSONObject(text)
        NetInfo(
            fingerprint = json.optString("net", ""),
            ip = json.optString("ip", ""),
            apMode = json.optBoolean("ap", false),
            token = json.optString("token", ""),
        )
    }.getOrNull()

    fun parseConfig(bytes: ByteArray): Config? {
        if (bytes.size < 6) return null
        val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val brightness = b.get(0).toInt() and 0xFF
        val volume = b.get(1).toInt() and 0xFF
        val flags = b.get(2).toInt() and 0xFF
        val threshold = b.get(3).toInt() and 0xFF
        val tz = b.getShort(4).toInt()
        return Config(
            brightness = brightness.coerceAtMost(100),
            volume = volume.coerceAtMost(100),
            voiceEnabled = flags and 0x01 != 0,
            fallEnabled = flags and 0x02 != 0,
            voiceThreshold = threshold.coerceAtMost(100),
            tzOffsetMinutes = tz,
        )
    }

    fun configPacket(
        brightness: Int,
        volume: Int,
        voiceEnabled: Boolean,
        fallEnabled: Boolean,
        voiceThreshold: Int,
        tzOffsetMinutes: Int,
    ): ByteArray {
        val b = ByteBuffer.allocate(16).order(ByteOrder.LITTLE_ENDIAN)
        b.put(brightness.coerceIn(0, 100).toByte())
        b.put(volume.coerceIn(0, 100).toByte())
        b.put(((if (voiceEnabled) 0x01 else 0) or (if (fallEnabled) 0x02 else 0)).toByte())
        b.put(voiceThreshold.coerceIn(0, 100).toByte())
        b.putShort(tzOffsetMinutes.coerceIn(-720, 840).toShort())
        repeat(10) { b.put(0) }
        return b.array()
    }

    fun timePacket(epochMillis: Long): ByteArray =
        ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putLong(epochMillis).array()

    fun ackPacket(eventId: Long): ByteArray =
        ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt((eventId and 0xFFFF_FFFFL).toInt()).array()

    fun netCredentials(ssid: String, password: String): ByteArray =
        "$ssid\n$password".toByteArray(Charsets.UTF_8)

    fun statusLabel(state: Int): String = when (state) {
        STATE_MONITORING -> "En vigilancia"
        STATE_FALL_ALERT -> "Alerta de caída"
        STATE_HELP_ALERT -> "Alerta de ayuda"
        STATE_ERROR -> "Revisar dispositivo"
        else -> "En espera"
    }

    fun eventName(type: Int): String = when (type) {
        EVENT_FALL -> "Caída detectada"
        EVENT_VOICE_HELP -> "Solicitud de ayuda por voz"
        EVENT_MANUAL_HELP -> "Solicitud de ayuda manual"
        EVENT_FALL_CANCELLED -> "Alerta cancelada"
        EVENT_SYSTEM -> "Aviso del dispositivo"
        else -> "Evento"
    }
}
