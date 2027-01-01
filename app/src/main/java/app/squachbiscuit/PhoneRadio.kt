package app.squachbiscuit

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.BluetoothLeScanner
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelUuid
import android.util.Log

/**
 * The phone's own Bluetooth: finds Biscuits, and hands every advert to the firmware whole. The Biscuit's text leaves out
 * the service UUIDs that name smart glasses, Tile tags and drones; the phone hears them.
 */
@SuppressLint("MissingPermission")
class PhoneRadio(private val manager: BluetoothManager, private val adapter: BluetoothAdapter) {
    /** [how] is what the list says about it: a signal strength, "paired" or "connected to this phone". */
    class Found(val address: String, val name: String, val how: String)
    private class Heard(val name: String, val rssi: Int, val at: Long)
    private val heardBiscuits = HashMap<String, Heard>()

    /** Adverts since the start, and why the last scan would not run ("" if it did). */
    @Volatile var adverts = 0; private set
    @Volatile var trouble = ""; private set

    private fun isBiscuit(name: String?) = name?.contains("biscuit", ignoreCase = true) == true

    /**
     * Every Biscuit that could be meant. One that is connected already, often by Biscuit Manager, goes quiet and no scan
     * finds it, but Android lets a second app share that connection, so paired and connected ones are listed too.
     */
    fun biscuits(): List<Found> {
        val out = LinkedHashMap<String, Found>()
        val now = System.currentTimeMillis()
        heardBiscuits.entries.filter { now - it.value.at < 60_000 }.sortedByDescending { it.value.rssi }
            .forEach { (mac, h) -> out[mac] = Found(mac, h.name, "${h.rssi} dBm") }
        if (adapter.isEnabled) {
            manager.getConnectedDevices(BluetoothProfile.GATT).filter { isBiscuit(it.name) }
                .forEach { out.putIfAbsent(it.address, Found(it.address, it.name, "connected to this phone")) }
            paired().filter { isBiscuit(it.name) }.forEach { out.putIfAbsent(it.address, it) }
        }
        return out.values.toList()
    }
    fun paired(): List<Found> = if (!adapter.isEnabled) emptyList()
        else adapter.bondedDevices.orEmpty().map { Found(it.address, it.name ?: "No name", "paired") }

    /** Our own Biscuit is not a sighting. */
    var ignore: String? = null

    private val main = Handler(Looper.getMainLooper())
    private var scanner: BluetoothLeScanner? = null

    private val callback = object : ScanCallback() {
        override fun onScanResult(type: Int, r: ScanResult) {
            adverts++
            val rec = r.scanRecord ?: return
            val mac = r.device.address
            // Either sign will do for the list: the person chooses, and connecting checks for the real services.
            if (isBiscuit(rec.deviceName) || rec.serviceUuids?.contains(ParcelUuid(BiscuitLink.SERVICE)) == true)
                main.post { heardBiscuits[mac] = Heard(rec.deviceName ?: "Maybe a Biscuit", r.rssi, System.currentTimeMillis()) }
            if (mac == ignore) return
            val kind = if (Build.VERSION.SDK_INT >= 35) r.device.addressType.let { if (it == 0 || it == 1) it else -1 } else -1
            Native.phoneAdvert(ByteArray(6) { mac.substring(it * 3, it * 3 + 2).toInt(16).toByte() }, kind, r.rssi, rec.bytes ?: return)
        }
        override fun onScanFailed(code: Int) {
            Log.w("PhoneRadio", "scan failed: $code")
            trouble = "Android refused the Bluetooth scan (code $code). Trying again in half a minute."
            main.removeCallbacks(restart)
            main.postDelayed(restart, 30_000)
        }
    }
    // Android quietly demotes a scan that runs for half an hour.
    private val restart: Runnable = object : Runnable { override fun run() { halt(); begin(); main.postDelayed(this, 10 * 60_000L) } }

    fun start() { stop(); main.post(restart) }
    fun stop() { main.removeCallbacks(restart); halt() }
    private fun begin() {
        if (!adapter.isEnabled) return
        trouble = ""
        scanner = adapter.bluetoothLeScanner
        scanner?.startScan(null, ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), callback)
    }
    private fun halt() {
        try { if (adapter.isEnabled) scanner?.stopScan(callback) } catch (e: IllegalStateException) { Log.w("PhoneRadio", "stop", e) }
        scanner = null
    }
}
