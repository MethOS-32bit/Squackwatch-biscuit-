package app.squachbiscuit

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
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
class PhoneRadio(private val adapter: BluetoothAdapter) {
    class Found(val address: String, val rssi: Int, val at: Long)
    val biscuits = LinkedHashMap<String, Found>()
    /** Our own Biscuit is not a sighting. */
    var ignore: String? = null

    private val main = Handler(Looper.getMainLooper())
    private var scanner: BluetoothLeScanner? = null

    private val callback = object : ScanCallback() {
        override fun onScanResult(type: Int, r: ScanResult) {
            val rec = r.scanRecord ?: return
            val mac = r.device.address
            if (rec.serviceUuids?.contains(ParcelUuid(BiscuitLink.SERVICE)) == true && rec.deviceName == "Biscuit")
                main.post { biscuits[mac] = Found(mac, r.rssi, System.currentTimeMillis()) }
            if (mac == ignore) return
            val kind = if (Build.VERSION.SDK_INT >= 35) r.device.addressType.let { if (it == 0 || it == 1) it else -1 } else -1
            Native.phoneAdvert(ByteArray(6) { mac.substring(it * 3, it * 3 + 2).toInt(16).toByte() }, kind, r.rssi, rec.bytes ?: return)
        }
        override fun onScanFailed(code: Int) { Log.w("PhoneRadio", "scan failed: $code") }
    }
    // Android quietly demotes a scan that runs for half an hour.
    private val restart = object : Runnable { override fun run() { halt(); begin(); main.postDelayed(this, 10 * 60_000L) } }

    fun start() { stop(); main.post(restart) }
    fun stop() { main.removeCallbacks(restart); halt() }
    private fun begin() {
        if (!adapter.isEnabled) return
        scanner = adapter.bluetoothLeScanner
        scanner?.startScan(null, ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), callback)
    }
    private fun halt() {
        try { if (adapter.isEnabled) scanner?.stopScan(callback) } catch (e: IllegalStateException) { Log.w("PhoneRadio", "stop", e) }
        scanner = null
    }
}
