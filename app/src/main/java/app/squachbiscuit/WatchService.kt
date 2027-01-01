package app.squachbiscuit

import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.ServiceInfo
import android.location.GnssStatus
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.os.Bundle
import android.os.IBinder
import android.os.Looper

/** Keeps the watch running with another app, such as a map, in front. */
@SuppressLint("MissingPermission")   // MainActivity starts it only once they are granted
class WatchService : Service() {
    companion object {
        var instance: WatchService? = null; private set
        var onScreen = false
        private const val RUNNING = "running"
        private const val CATCHES = "catches"
        private const val STOP = "app.squachbiscuit.STOP"
    }

    lateinit var link: BiscuitLink; private set
    lateinit var radio: PhoneRadio; private set
    private var up = false
    private var satellites = 0
    val prefs by lazy { getSharedPreferences("app", MODE_PRIVATE) }

    override fun onBind(i: Intent?): IBinder? = null

    override fun onStartCommand(i: Intent?, flags: Int, id: Int): Int {
        if (i?.action == STOP) { stopSelf(); return START_NOT_STICKY }
        if (up) return START_NOT_STICKY
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel(RUNNING, "Running", NotificationManager.IMPORTANCE_LOW))
        nm.createNotificationChannel(NotificationChannel(CATCHES, "Catches", NotificationManager.IMPORTANCE_HIGH))
        startForeground(1, running(), ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE or ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION)
        val manager = getSystemService(BluetoothManager::class.java)
        val adapter = manager.adapter
        if (adapter == null) { stopSelf(); return START_NOT_STICKY }
        up = true
        link = BiscuitLink(this, adapter)
        radio = PhoneRadio(manager, adapter)
        instance = this
        Engine.onCatch = { what -> if (!onScreen) nm.notify(2, caught(what)) }
        Native.hideUnsupported(prefs.getBoolean("hide", true))
        Engine.start(this)
        Native.biscuitPatrol(prefs.getBoolean("patrol", true))
        registerReceiver(bluetooth, IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED))
        if (adapter.isEnabled) radiosOn()
        val lm = getSystemService(LocationManager::class.java)
        if (lm.allProviders.contains(LocationManager.GPS_PROVIDER)) {
            lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1000L, 0f, place, Looper.getMainLooper())
            lm.registerGnssStatusCallback(sky, null)
        }
        return START_NOT_STICKY
    }

    private fun radiosOn() {
        radio.start()
        prefs.getString("biscuit", null)?.let { choose(it) }
    }

    fun choose(mac: String?) {
        prefs.edit().putString("biscuit", mac).apply()
        radio.ignore = mac
        if (mac == null) link.disconnect() else link.connect(mac)
    }

    override fun onDestroy() {
        if (up) {
            up = false
            unregisterReceiver(bluetooth)
            link.disconnect()
            radio.stop()
            getSystemService(LocationManager::class.java).run { removeUpdates(place); unregisterGnssStatusCallback(sky) }
            Engine.onCatch = null
            Engine.pause()
            instance = null
        }
        super.onDestroy()
    }

    private val bluetooth = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
            when (i.getIntExtra(BluetoothAdapter.EXTRA_STATE, 0)) {
                BluetoothAdapter.STATE_ON -> radiosOn()
                BluetoothAdapter.STATE_TURNING_OFF -> { radio.stop(); link.disconnect() }
            }
        }
    }
    private val sky = object : GnssStatus.Callback() {
        override fun onSatelliteStatusChanged(s: GnssStatus) { satellites = (0 until s.satelliteCount).count { s.usedInFix(it) } }
    }
    private val place = object : LocationListener {
        override fun onLocationChanged(l: Location) =
            Native.location(l.latitude, l.longitude, l.altitude, l.speed.toDouble(), l.bearing.toDouble(), l.accuracy.toDouble(), satellites, l.time / 1000)
        override fun onProviderEnabled(p: String) {}
        override fun onProviderDisabled(p: String) {}
        @Deprecated("called on Android 10") override fun onStatusChanged(p: String?, s: Int, b: Bundle?) {}
    }

    private fun open() = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
    private fun running(): Notification = Notification.Builder(this, RUNNING).setSmallIcon(R.drawable.ic_eye)
        .setContentTitle("SquachWatch is listening").setContentIntent(open()).setOngoing(true)
        .addAction(Notification.Action.Builder(null, "Stop",
            PendingIntent.getService(this, 1, Intent(this, WatchService::class.java).setAction(STOP), PendingIntent.FLAG_IMMUTABLE)).build())
        .build()
    private fun caught(what: String): Notification = Notification.Builder(this, CATCHES).setSmallIcon(R.drawable.ic_eye)
        .setContentTitle("Possible $what".trim()).setContentText("Tap to see it in the log").setContentIntent(open())
        .setAutoCancel(true).build()
}
