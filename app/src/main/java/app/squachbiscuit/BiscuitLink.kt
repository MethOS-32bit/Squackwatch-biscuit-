package app.squachbiscuit

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothProfile
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import java.util.UUID

/** The Biscuit's GATT connection. What is said over it is decided in native/core/biscuit.cpp. Main thread only. */
@SuppressLint("MissingPermission")   // WatchService does not start without them
@Suppress("DEPRECATION")             // the old write calls work on every version this app runs on
class BiscuitLink(private val context: Context, private val adapter: BluetoothAdapter) {
    companion object {
        val SERVICE: UUID = UUID.fromString("4fafc201-1fb5-459e-8fcc-c5c9c331914b")
        private val COMMAND = UUID.fromString("beb5483e-36e1-4688-b7f5-ea07361b26a8")
        private val RESPONSE = UUID.fromString("beb5483e-36e1-4688-b7f5-ea07361b26a9")
        private val CCCD = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")
    }

    private val main = Handler(Looper.getMainLooper())     // Android's callbacks arrive here
    private val timers = Handler(Looper.getMainLooper())   // ours, so clearing them loses none of those
    private var gatt: BluetoothGatt? = null
    private var command: BluetoothGattCharacteristic? = null
    private var discovering = false
    private var writing = false
    private var writeAt = 0L
    private var tries = 0

    /** The Biscuit to stay connected to, or null. */
    var address: String? = null; private set
    var ready = false; private set
    var note = "No Biscuit chosen"; private set

    fun connect(mac: String) {
        disconnect()
        address = mac
        tries = 0
        open()
    }

    fun disconnect() {
        address = null
        timers.removeCallbacksAndMessages(null)
        val g = gatt
        if (g != null && ready) {
            write("CMD:stopscan:\n")
            gatt = null
            main.postDelayed({ g.disconnect(); g.close() }, 400)
        }
        lost("No Biscuit chosen")
    }

    private fun open() {
        val mac = address ?: return
        note = if (tries == 0) "Connecting" else "Reconnecting"
        tries++
        // A paired device's own record knows its address type; a bare address is taken to be public.
        val device = adapter.bondedDevices.orEmpty().firstOrNull { it.address == mac } ?: adapter.getRemoteDevice(mac)
        gatt = device.connectGatt(context, false, callback, BluetoothDevice.TRANSPORT_LE,
            BluetoothDevice.PHY_LE_1M_MASK, main)
        // Android can sit on a connection for ever without a word.
        timers.postDelayed({ if (!ready) { lost("No answer"); retry() } }, 20_000)
    }
    private fun retry() {
        timers.removeCallbacksAndMessages(null)
        if (address != null) timers.postDelayed({ open() }, if (tries < 4) 2_000L else 15_000L)
    }
    private fun lost(why: String) {
        ready = false; writing = false; discovering = false; command = null; note = why
        gatt?.close()
        gatt = null
        Native.biscuitDisconnected()
    }

    private val pump = object : Runnable {
        override fun run() {
            if (!ready) return
            val now = System.currentTimeMillis()
            if (writing && now - writeAt > 3_000) writing = false
            if (!writing) Native.biscuitNext(now / 1000)?.let { write(it) }
            timers.postDelayed(this, 150)
        }
    }
    private fun write(s: String) {
        val c = command ?: return
        c.value = s.toByteArray()
        c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
        writing = gatt?.writeCharacteristic(c) ?: false
        writeAt = System.currentTimeMillis()
    }

    private fun discover(g: BluetoothGatt) { if (!discovering) { discovering = true; g.discoverServices() } }

    private val callback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, state: Int) {
            if (g !== gatt) return
            if (state == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                if (!g.requestMtu(517)) discover(g)
                timers.postDelayed({ if (g === gatt) discover(g) }, 2_000)   // some phones never report the MTU
            } else if (state == BluetoothProfile.STATE_DISCONNECTED) {
                Log.i("Biscuit", "disconnected, status $status")
                lost("Out of reach"); retry()
            }
        }
        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) { if (g === gatt) discover(g) }
        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            if (g !== gatt) return
            val s = g.getService(SERVICE)
            val rx = s?.getCharacteristic(RESPONSE)
            val cccd = rx?.getDescriptor(CCCD)
            command = s?.getCharacteristic(COMMAND)
            if (rx == null || cccd == null || command == null) {
                Log.w("Biscuit", "services: " + g.services.joinToString { it.uuid.toString() })
                address = null; timers.removeCallbacksAndMessages(null); lost("That is not a Biscuit"); return
            }
            g.setCharacteristicNotification(rx, true)
            cccd.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
            g.writeDescriptor(cccd)
        }
        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) {
            if (g !== gatt || d.uuid != CCCD) return
            timers.removeCallbacksAndMessages(null)
            if (status != BluetoothGatt.GATT_SUCCESS) { lost("Refused, status $status"); retry(); return }
            ready = true; tries = 0; note = "Connected"
            Native.biscuitConnected()
            Engine.post { Native.say("Biscuit linked. My ears just got bigger.") }
            timers.post(pump)
        }
        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) { if (g === gatt) writing = false }
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            if (Build.VERSION.SDK_INT < 33 && g === gatt) Native.biscuitReceived(c.value ?: return)
        }
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            if (g === gatt) Native.biscuitReceived(value)
        }
    }
}
