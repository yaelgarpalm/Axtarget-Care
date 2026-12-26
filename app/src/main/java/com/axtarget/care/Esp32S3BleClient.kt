package com.axtarget.care

import android.Manifest
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import org.json.JSONObject
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.ArrayDeque
import java.util.UUID

/**
 * Cliente BLE del ESP32-S3-Touch-LCD-1.46.
 *
 * Usa el mismo servicio heredado que el UNO Q (la app puede seguir filtrando por
 * 6b9f0001…) y detecta el servicio extendido para estado, constantes vitales,
 * eventos y configuración.
 *
 * La app empareja la pulsera automáticamente (emparejamiento «Just Works» con
 * enlace LE Secure Connections): si Android no tiene el vínculo, lo crea y
 * conecta al terminar. El firmware exige enlace cifrado para escrituras y para
 * la característica de red.
 *
 * No requiere Internet: todo el intercambio es local por Bluetooth.
 */
internal class Esp32S3BleClient(
    context: Context,
    private val onReading: (JSONObject) -> Unit,
    private val onStatus: (String) -> Unit,
    private val onEvent: (BleProtocol.Event) -> Unit = {},
    private val onDeviceStatus: (BleProtocol.Status) -> Unit = {},
    private val onNetInfo: (BleProtocol.NetInfo) -> Unit = {},
    private val onConfig: (BleProtocol.Config) -> Unit = {},
    private val onReady: () -> Unit = {},
) {
    private val appContext = context.applicationContext
    private val handler = Handler(Looper.getMainLooper())
    private val manager = appContext.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager
    private var scanner = manager.adapter?.bluetoothLeScanner
    private var scanCallback: ScanCallback? = null
    private var gatt: BluetoothGatt? = null
    private var scanning = false
    private var active = false

    private var pendingDevice: BluetoothDevice? = null
    private var bondRequested = false
    private var receiverRegistered = false

    private var notifyQueue = emptyList<BluetoothGattCharacteristic>()
    private var notifyIndex = 0
    private val writes = ArrayDeque<Pair<UUID, ByteArray>>()
    private var writeInFlight = false
    private val reads = ArrayDeque<UUID>()
    private var readInFlight = false
    private var setupDone = false

    private var bpm: Int? = null
    private var spo2: Int? = null
    private var falls: Long? = null
    private var status: BleProtocol.Status? = null
    private var lastVitalsEmit = 0L

    @Volatile var isConnected: Boolean = false
        private set
    @Volatile var hasExtendedService: Boolean = false
        private set

    private val scanTimeoutTask = Runnable {
        if (active && scanning) {
            stopScan()
            retry("ESP32-S3 no encontrado. Acerca la pulsera, comprueba que esté encendida y vuelve a conectar.")
        }
    }

    private val connectTimeoutTask = Runnable {
        val current = gatt
        if (active && current != null && !isConnected) {
            disconnectAndRetry(current, "La pulsera ESP32-S3 no respondió a tiempo; buscando de nuevo…")
        }
    }

    private val bondTimeoutTask = Runnable {
        val device = pendingDevice ?: return@Runnable
        if (gatt != null) return@Runnable
        if (device.bondState == BluetoothDevice.BOND_BONDED) {
            connectPending()
        } else {
            pendingDevice = null
            bondRequested = false
            retry("Android no completó el emparejamiento de la pulsera ESP32-S3. Acepta la solicitud si aparece y vuelve a conectar.")
        }
    }

    private val bondReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context?, intent: Intent?) {
            if (intent?.action != BluetoothDevice.ACTION_BOND_STATE_CHANGED) return
            val device = if (Build.VERSION.SDK_INT >= 33) {
                intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
            } else {
                @Suppress("DEPRECATION")
                intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE)
            }
            val expected = pendingDevice ?: return
            if (device == null || runCatching { device.address != expected.address }.getOrDefault(true)) return
            val state = intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.BOND_NONE)
            val previous = intent.getIntExtra(EXTRA_PREVIOUS_BOND_STATE, BluetoothDevice.BOND_NONE)
            when (state) {
                BluetoothDevice.BOND_BONDED -> {
                    handler.removeCallbacks(bondTimeoutTask)
                    connectPending()
                }
                BluetoothDevice.BOND_NONE -> if (bondRequested && previous == BluetoothDevice.BOND_BONDING) {
                    handler.removeCallbacks(bondTimeoutTask)
                    pendingDevice = null
                    bondRequested = false
                    retry("No se pudo emparejar la pulsera ESP32-S3. Acepta la solicitud de emparejamiento y vuelve a conectar.")
                }
            }
        }
    }

    fun start() {
        if (active) return
        active = true
        registerBondReceiver()
        handler.post { beginScan() }
    }

    fun stop() {
        active = false
        isConnected = false
        hasExtendedService = false
        handler.removeCallbacksAndMessages(null)
        stopScan()
        unregisterBondReceiver()
        pendingDevice = null
        bondRequested = false
        notifyQueue = emptyList()
        writes.clear()
        writeInFlight = false
        reads.clear()
        readInFlight = false
        setupDone = false
        bpm = null; spo2 = null; falls = null; status = null
        runCatching { gatt?.disconnect(); gatt?.close() }
        gatt = null
    }

    private fun registerBondReceiver() {
        if (receiverRegistered) return
        runCatching {
            val filter = IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED)
            if (Build.VERSION.SDK_INT >= 33) {
                appContext.registerReceiver(bondReceiver, filter, Context.RECEIVER_NOT_EXPORTED)
            } else {
                appContext.registerReceiver(bondReceiver, filter)
            }
            receiverRegistered = true
        }
    }

    private fun unregisterBondReceiver() {
        if (!receiverRegistered) return
        runCatching { appContext.unregisterReceiver(bondReceiver) }
        receiverRegistered = false
    }

    private fun hasScanPermission(): Boolean = if (Build.VERSION.SDK_INT >= 31) {
        appContext.checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) == PackageManager.PERMISSION_GRANTED &&
            appContext.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED
    } else appContext.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED

    private fun beginScan() {
        if (!active || isConnected || gatt != null || scanning || pendingDevice != null) return
        if (!hasScanPermission()) {
            publishStatus("Permite dispositivos cercanos para conectar la pulsera ESP32-S3.")
            return
        }
        val adapter = manager.adapter
        if (adapter == null || !adapter.isEnabled) {
            publishStatus("Activa Bluetooth para buscar la pulsera ESP32-S3.")
            handler.postDelayed({ beginScan() }, RETRY_DELAY_MS)
            return
        }
        scanner = adapter.bluetoothLeScanner
        val activeScanner = scanner
        if (activeScanner == null) {
            publishStatus("Este teléfono no admite la búsqueda BLE.")
            handler.postDelayed({ beginScan() }, RETRY_DELAY_MS)
            return
        }
        publishStatus("Buscando la pulsera ESP32-S3 por Bluetooth…")
        val callback = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                if (!active || gatt != null || pendingDevice != null || isConnected) return
                // El reloj se anuncia como «axtarget watch» en el paquete de
                // anuncio principal. Se escanea sin filtro de UUID: se acepta el
                // dispositivo que coincide por nombre, o por el servicio heredado
                // si el nombre aún no llegó en la respuesta de escaneo.
                val advertisedName = result.scanRecord?.deviceName ?: result.device.name
                val nameMatches = advertisedName != null &&
                    ACCEPTED_NAMES.any { advertisedName.startsWith(it, ignoreCase = true) }
                val legacyService = result.scanRecord?.serviceUuids
                    ?.any { it.uuid == BleProtocol.LEGACY_SERVICE } == true
                if (!nameMatches && !(advertisedName.isNullOrBlank() && legacyService)) return
                stopScan()
                pendingDevice = result.device
                val bonded = runCatching { result.device.bondState == BluetoothDevice.BOND_BONDED }.getOrDefault(false)
                if (bonded) {
                    connectPending()
                } else {
                    publishStatus("Pulsera encontrada; emparejando con el teléfono…")
                    bondRequested = true
                    val started = runCatching { result.device.createBond() }.getOrDefault(false)
                    if (!started) {
                        bondRequested = false
                        connectPending()
                    } else {
                        handler.removeCallbacks(bondTimeoutTask)
                        handler.postDelayed(bondTimeoutTask, BOND_TIMEOUT_MS)
                    }
                }
            }

            override fun onScanFailed(errorCode: Int) {
                if (this !== scanCallback) return
                stopScan()
                retry("No se pudo buscar la pulsera ESP32-S3 (BLE $errorCode).")
            }
        }
        scanCallback = callback
        scanning = true
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        runCatching { activeScanner.startScan(null, settings, callback) }
            .onFailure { stopScan(); retry("No se pudo iniciar Bluetooth: ${it.javaClass.simpleName}.") }
        handler.removeCallbacks(scanTimeoutTask)
        handler.postDelayed(scanTimeoutTask, SCAN_WINDOW_MS)
    }

    private fun connectPending() {
        val device = pendingDevice ?: return
        if (!active || gatt != null || isConnected) return
        pendingDevice = null
        bondRequested = false
        publishStatus("Pulsera encontrada; conectando…")
        val opened = runCatching {
            device.connectGatt(appContext, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
        }.getOrNull()
        gatt = opened
        if (opened == null) {
            retry("No se pudo abrir la conexión BLE.")
            return
        }
        handler.removeCallbacks(connectTimeoutTask)
        handler.postDelayed(connectTimeoutTask, CONNECT_TIMEOUT_MS)
    }

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(connectedGatt: BluetoothGatt, status: Int, newState: Int) {
            if (status != BluetoothGatt.GATT_SUCCESS) {
                disconnectAndRetry(connectedGatt, "La conexión BLE de la pulsera ESP32-S3 se interrumpió ($status).")
                return
            }
            when (newState) {
                BluetoothProfile.STATE_CONNECTED -> {
                    gatt = connectedGatt
                    val started = runCatching { connectedGatt.discoverServices() }.getOrDefault(false)
                    if (!started) disconnectAndRetry(connectedGatt, "No se pudieron consultar los servicios BLE.")
                }
                BluetoothProfile.STATE_DISCONNECTED -> disconnectAndRetry(connectedGatt, "Pulsera ESP32-S3 desconectada; buscando de nuevo…")
            }
        }

        override fun onServicesDiscovered(connectedGatt: BluetoothGatt, status: Int) {
            if (status != BluetoothGatt.GATT_SUCCESS) {
                disconnectAndRetry(connectedGatt, "No se pudieron leer los servicios de la pulsera.")
                return
            }
            val legacy = connectedGatt.getService(BleProtocol.LEGACY_SERVICE)
            val pulse = legacy?.getCharacteristic(BleProtocol.LEGACY_BPM)
            val oxygen = legacy?.getCharacteristic(BleProtocol.LEGACY_SPO2)
            val fallCount = legacy?.getCharacteristic(BleProtocol.LEGACY_FALLS)
            if (pulse == null || oxygen == null || fallCount == null) {
                disconnectAndRetry(connectedGatt, "La pulsera no ofrece el servicio AxTarget esperado.")
                return
            }
            handler.removeCallbacks(connectTimeoutTask)
            val extended = connectedGatt.getService(BleProtocol.EXT_SERVICE)
            hasExtendedService = extended != null
            val chars = mutableListOf(pulse, oxygen, fallCount)
            if (extended != null) {
                listOf(
                    BleProtocol.EXT_STATUS,
                    BleProtocol.EXT_VITALS,
                    BleProtocol.EXT_EVENTS,
                ).forEach { uuid -> extended.getCharacteristic(uuid)?.let(chars::add) }
            }
            notifyQueue = chars
            notifyIndex = 0
            enableNextNotification(connectedGatt)
        }

        override fun onDescriptorWrite(connectedGatt: BluetoothGatt, descriptor: BluetoothGattDescriptor, status: Int) {
            if (status != BluetoothGatt.GATT_SUCCESS) {
                disconnectAndRetry(connectedGatt, "No se pudo activar el envío de datos BLE.")
                return
            }
            notifyIndex++
            enableNextNotification(connectedGatt)
        }

        @Suppress("DEPRECATION")
        override fun onCharacteristicChanged(connectedGatt: BluetoothGatt, characteristic: BluetoothGattCharacteristic) {
            acceptNotification(connectedGatt, characteristic, characteristic.value ?: ByteArray(0))
        }

        override fun onCharacteristicChanged(
            connectedGatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray,
        ) {
            acceptNotification(connectedGatt, characteristic, value)
        }

        override fun onCharacteristicRead(
            connectedGatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray,
            status: Int,
        ) {
            finishRead(connectedGatt, characteristic, value, status)
        }

        @Suppress("DEPRECATION")
        override fun onCharacteristicRead(connectedGatt: BluetoothGatt, characteristic: BluetoothGattCharacteristic, status: Int) {
            finishRead(connectedGatt, characteristic, characteristic.value ?: ByteArray(0), status)
        }

        override fun onCharacteristicWrite(connectedGatt: BluetoothGatt, characteristic: BluetoothGattCharacteristic, status: Int) {
            writeInFlight = false
            if (status != BluetoothGatt.GATT_SUCCESS) publishStatus("El dispositivo rechazó una escritura BLE ($status).")
            writeNext(connectedGatt)
        }
    }

    private fun enableNextNotification(connectedGatt: BluetoothGatt) {
        val characteristic = notifyQueue.getOrNull(notifyIndex)
        if (characteristic == null) {
            isConnected = true
            publishStatus(
                if (hasExtendedService) "Pulsera ESP32-S3 conectada (protocolo extendido); recibiendo datos."
                else "Pulsera ESP32-S3 conectada (solo servicio heredado)."
            )
            if (hasExtendedService) beginSetup(connectedGatt) else finishSetup(connectedGatt)
            return
        }
        if (!connectedGatt.setCharacteristicNotification(characteristic, true)) {
            disconnectAndRetry(connectedGatt, "Android rechazó las notificaciones de la pulsera.")
            return
        }
        val descriptor = characteristic.getDescriptor(BleProtocol.CCCD)
        if (descriptor == null) {
            disconnectAndRetry(connectedGatt, "Falta la configuración BLE de notificaciones.")
            return
        }
        val result = if (Build.VERSION.SDK_INT >= 33) {
            connectedGatt.writeDescriptor(descriptor, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
        } else {
            @Suppress("DEPRECATION")
            descriptor.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
            @Suppress("DEPRECATION")
            if (connectedGatt.writeDescriptor(descriptor)) BluetoothGatt.GATT_SUCCESS else BluetoothGatt.GATT_FAILURE
        }
        if (result != BluetoothGatt.GATT_SUCCESS) disconnectAndRetry(connectedGatt, "No se pudo activar una notificación BLE.")
    }

    /** Lee configuración, estado, vitales y red, una operación a la vez. */
    private fun beginSetup(connectedGatt: BluetoothGatt) {
        setupDone = false
        reads.clear()
        listOf(BleProtocol.EXT_CONFIG, BleProtocol.EXT_STATUS, BleProtocol.EXT_VITALS, BleProtocol.EXT_NET).forEach(reads::add)
        readInFlight = false
        readNext(connectedGatt)
        handler.removeCallbacks(setupTimeoutTask)
        handler.postDelayed(setupTimeoutTask, SETUP_TIMEOUT_MS)
    }

    private fun readNext(connectedGatt: BluetoothGatt) {
        if (readInFlight || setupDone) return
        var uuid = reads.pollFirst()
        while (uuid != null) {
            val characteristic = connectedGatt.getService(BleProtocol.EXT_SERVICE)?.getCharacteristic(uuid)
            if (characteristic != null) {
                readInFlight = true
                val ok = runCatching { connectedGatt.readCharacteristic(characteristic) }.getOrDefault(false)
                if (ok) return
                readInFlight = false
            }
            uuid = reads.pollFirst()
        }
        finishSetup(connectedGatt)
    }

    private fun finishRead(
        connectedGatt: BluetoothGatt,
        characteristic: BluetoothGattCharacteristic,
        value: ByteArray,
        status: Int,
    ) {
        if (status == BluetoothGatt.GATT_SUCCESS) acceptNotification(connectedGatt, characteristic, value)
        if (!setupDone && characteristic.uuid in SETUP_UUIDS) {
            readInFlight = false
            readNext(connectedGatt)
        }
    }

    private val setupTimeoutTask = Runnable {
        val current = gatt
        if (current != null) finishSetup(current)
    }

    private fun finishSetup(connectedGatt: BluetoothGatt) {
        if (setupDone) return
        setupDone = true
        handler.removeCallbacks(setupTimeoutTask)
        // Sincroniza el RTC del dispositivo con la hora del teléfono.
        syncTime()
        handler.post { onReady() }
    }

    private fun acceptNotification(connectedGatt: BluetoothGatt, characteristic: BluetoothGattCharacteristic, value: ByteArray) {
        when (characteristic.uuid) {
            BleProtocol.LEGACY_BPM -> if (value.size >= 2) bpm = unsigned16(value)
            BleProtocol.LEGACY_SPO2 -> if (value.isNotEmpty()) spo2 = value[0].toInt() and 0xFF
            BleProtocol.LEGACY_FALLS -> if (value.size >= 4) falls = unsigned32(value)
            BleProtocol.EXT_STATUS -> BleProtocol.parseStatus(value)?.let {
                status = it
                if (falls == null) falls = it.fallCount
                handler.post { onDeviceStatus(it) }
            }
            BleProtocol.EXT_VITALS -> BleProtocol.parseVitals(value)?.let { vitals ->
                bpm = vitals.bpm
                spo2 = vitals.spo2
                emitReading(vitals)
            }
            BleProtocol.EXT_EVENTS -> BleProtocol.parseEvent(value)?.let { event ->
                handler.post { onEvent(event) }
            }
            BleProtocol.EXT_CONFIG -> BleProtocol.parseConfig(value)?.let { config ->
                handler.post { onConfig(config) }
            }
            BleProtocol.EXT_NET -> {
                val text = value.toString(Charsets.UTF_8)
                BleProtocol.parseNetInfo(text)?.let { info -> handler.post { onNetInfo(info) } }
            }
        }
    }

    private fun emitReading(vitals: BleProtocol.Vitals) {
        val now = System.currentTimeMillis()
        if (now - lastVitalsEmit < 1000L) return
        lastVitalsEmit = now
        val current = status
        val captured = if (vitals.epochSeconds > 1_700_000_000L) vitals.epochSeconds * 1000 else now
        val sample = JSONObject()
            .put("source", "esp32s3_ble")
            .put("device", "esp32s3-axtarget-care")
            .put("bpm", vitals.bpm)
            .put("spo2", vitals.spo2)
            .put("heart_rate_bpm", vitals.bpm)
            .put("spo2_percent", vitals.spo2)
            .put("caidas", falls ?: 0L)
            .put("fall_count", falls ?: 0L)
            .put("quality", vitals.quality)
            .put("finger", vitals.fingerDetected)
            .put("captured_at_ms", captured)
        current?.let {
            sample.put("battery", it.batteryPercent)
            sample.put("battery_mv", it.batteryMv)
            sample.put("device_state", it.state)
            sample.put("voice_enabled", it.voiceEnabled)
            sample.put("fall_enabled", it.fallEnabled)
            sample.put("monitoring", it.monitoring)
            sample.put("uptime_s", it.uptimeSeconds)
            sample.put("firmware", it.version)
        }
        handler.post { onReading(sample) }
    }

    /* ---------- Escrituras (cola de una operación a la vez) ---------- */

    private fun enqueue(uuid: UUID, value: ByteArray) {
        if (!isConnected) return
        writes.addLast(uuid to value)
        gatt?.let { writeNext(it) }
    }

    private fun writeNext(connectedGatt: BluetoothGatt) {
        if (writeInFlight) return
        var next = writes.pollFirst()
        while (next != null) {
            val characteristic = connectedGatt.getService(BleProtocol.EXT_SERVICE)?.getCharacteristic(next.first)
            if (characteristic != null) {
                writeInFlight = true
                val ok = if (Build.VERSION.SDK_INT >= 33) {
                    connectedGatt.writeCharacteristic(characteristic, next.second, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) ==
                        BluetoothGatt.GATT_SUCCESS
                } else {
                    @Suppress("DEPRECATION")
                    characteristic.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                    @Suppress("DEPRECATION")
                    characteristic.value = next.second
                    @Suppress("DEPRECATION")
                    connectedGatt.writeCharacteristic(characteristic)
                }
                if (ok) return
                writeInFlight = false
                publishStatus("No se pudo enviar un comando a la pulsera.")
            }
            next = writes.pollFirst()
        }
    }

    fun sendCommand(command: Int) {
        enqueue(BleProtocol.EXT_COMMAND, byteArrayOf(command.toByte()))
    }

    fun acknowledge(event: BleProtocol.Event) {
        enqueue(BleProtocol.EXT_ACK, BleProtocol.ackPacket(event.id))
    }

    fun syncTime(epochMillis: Long = System.currentTimeMillis()) {
        enqueue(BleProtocol.EXT_TIME, BleProtocol.timePacket(epochMillis))
    }

    fun sendConfig(
        brightness: Int,
        volume: Int,
        voiceEnabled: Boolean,
        fallEnabled: Boolean,
        voiceThreshold: Int,
        tzOffsetMinutes: Int,
    ) {
        enqueue(
            BleProtocol.EXT_CONFIG,
            BleProtocol.configPacket(brightness, volume, voiceEnabled, fallEnabled, voiceThreshold, tzOffsetMinutes),
        )
    }

    fun sendWifiCredentials(ssid: String, password: String) {
        enqueue(BleProtocol.EXT_NET, BleProtocol.netCredentials(ssid, password))
    }

    private fun disconnectAndRetry(connectedGatt: BluetoothGatt, message: String) {
        handler.removeCallbacks(connectTimeoutTask)
        handler.removeCallbacks(setupTimeoutTask)
        if (gatt === connectedGatt) gatt = null
        isConnected = false
        hasExtendedService = false
        notifyQueue = emptyList()
        writes.clear()
        writeInFlight = false
        reads.clear()
        readInFlight = false
        setupDone = false
        pendingDevice = null
        bondRequested = false
        bpm = null; spo2 = null; falls = null; status = null
        runCatching { connectedGatt.disconnect(); connectedGatt.close() }
        retry(message)
    }

    private fun retry(message: String) {
        if (!active) return
        publishStatus(message)
        handler.removeCallbacks(retryTask)
        handler.postDelayed(retryTask, RETRY_DELAY_MS)
    }

    private val retryTask = Runnable { beginScan() }

    private fun stopScan() {
        handler.removeCallbacks(scanTimeoutTask)
        val callback = scanCallback
        if (callback != null) runCatching { scanner?.stopScan(callback) }
        scanCallback = null
        scanning = false
    }

    private fun publishStatus(status: String) = handler.post { onStatus(status) }

    private fun unsigned16(value: ByteArray): Int =
        ByteBuffer.wrap(value, 0, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF

    private fun unsigned32(value: ByteArray): Long =
        ByteBuffer.wrap(value, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int.toLong() and 0xFFFF_FFFFL

    companion object {
        private const val SCAN_WINDOW_MS = 20_000L
        private const val RETRY_DELAY_MS = 3_000L
        private const val CONNECT_TIMEOUT_MS = 15_000L
        private const val BOND_TIMEOUT_MS = 20_000L
        private const val SETUP_TIMEOUT_MS = 4_000L
        private const val EXTRA_PREVIOUS_BOND_STATE = "android.bluetooth.device.extra.PREVIOUS_BOND_STATE"
        /** Nombres anunciados por el firmware ESP32-S3 en el paquete de anuncio. */
        private val ACCEPTED_NAMES = listOf("axtarget watch", "AxTarget S3")
        private val SETUP_UUIDS = setOf(
            BleProtocol.EXT_CONFIG,
            BleProtocol.EXT_STATUS,
            BleProtocol.EXT_VITALS,
            BleProtocol.EXT_NET,
        )
    }
}
