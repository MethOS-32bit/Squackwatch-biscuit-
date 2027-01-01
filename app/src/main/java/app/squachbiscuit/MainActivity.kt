package app.squachbiscuit

import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.app.AlertDialog
import android.bluetooth.BluetoothManager
import android.content.ContentValues
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Color
import android.location.LocationManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.MediaStore
import android.provider.Settings
import android.view.Gravity
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.WindowManager
import android.widget.ArrayAdapter
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.TextView
import android.widget.Toast

class MainActivity : Activity(), SurfaceHolder.Callback {
    private val main = Handler(Looper.getMainLooper())
    private lateinit var strip: TextView
    private var asked = false
    private val prefs by lazy { getSharedPreferences("app", MODE_PRIVATE) }

    private val needed = buildList {
        add(Manifest.permission.ACCESS_FINE_LOCATION)
        add(Manifest.permission.ACCESS_COARSE_LOCATION)
        if (Build.VERSION.SDK_INT >= 31) { add(Manifest.permission.BLUETOOTH_SCAN); add(Manifest.permission.BLUETOOTH_CONNECT) }
    }
    private fun granted() = needed.all { checkSelfPermission(it) == PackageManager.PERMISSION_GRANTED }

    @SuppressLint("ClickableViewAccessibility")
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        val dp = resources.displayMetrics.density
        strip = TextView(this).apply {
            textSize = 14f
            gravity = Gravity.CENTER_VERTICAL; minHeight = (48 * dp).toInt(); setPadding((12 * dp).toInt(), 0, (12 * dp).toInt(), 0)
            maxLines = 1
            setOnClickListener { menu() }
        }
        dress()
        val screen = SurfaceView(this).apply {
            holder.addCallback(this@MainActivity)
            contentDescription = "SquachWatch screen"
            setOnTouchListener { _, e ->
                when (e.actionMasked) {
                    MotionEvent.ACTION_DOWN, MotionEvent.ACTION_MOVE -> Engine.touch(true, e.x, e.y)
                    MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> Engine.touch(false, e.x, e.y)
                }
                true
            }
        }
        setContentView(LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.BLACK)
            fitsSystemWindows = true
            addView(strip, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT))
            addView(screen, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f))
        })
    }

    override fun onStart() {
        super.onStart()
        WatchService.onScreen = true
        Engine.onTool = { which ->
            runOnUiThread {
                if (which == 2) startActivity(Intent(this, ChannelActivity::class.java))
                else AlertDialog.Builder(this).setTitle("Human Sensing").setMessage("This needs raw signal data from an ESP32's own " +
                    "radio. The Biscuit does not send it, and Android does not give it to apps.").setPositiveButton("Close", null).show()
            }
        }
        if (granted()) begin() else if (!asked) { asked = true; explain() }
        main.post(refresh)
    }
    override fun onStop() { WatchService.onScreen = false; Engine.onTool = null; main.removeCallbacks(refresh); super.onStop() }

    private fun begin() {
        if (WatchService.instance == null) startForegroundService(Intent(this, WatchService::class.java))
    }

    private fun explain() {
        AlertDialog.Builder(this).setTitle("Before we start")
            .setMessage("SquachWatch needs Bluetooth to reach your Biscuit and to listen for nearby devices. Android ties that to " +
                "location, which is also what puts places in your log. Nothing leaves this phone unless you send it.")
            .setPositiveButton("Continue") { _, _ ->
                requestPermissions((needed + if (Build.VERSION.SDK_INT >= 33) listOf(Manifest.permission.POST_NOTIFICATIONS) else emptyList()).toTypedArray(), 1)
            }.setCancelable(false).show()
    }
    override fun onRequestPermissionsResult(code: Int, p: Array<out String>, r: IntArray) {
        if (granted()) begin()
    }

    private val refresh = object : Runnable {
        override fun run() {
            val s = WatchService.instance
            strip.text = "\u2630  " + when {
                !granted() -> "Permission needed. Tap here."
                s == null -> "Stopped. Tap to start."
                s.link.ready -> "Biscuit: " + String(Native.biscuitStatus(), Charsets.UTF_8) + if (Engine.wardriving) ", wardriving" else ""
                s.link.address != null -> "Biscuit: ${s.link.note}"
                s.link.note == "That is not a Biscuit" -> "That was not a Biscuit. Tap to choose again."
                else -> "Phone Bluetooth only. Tap to add your Biscuit."
            }
            main.postDelayed(this, 500)
        }
    }

    private fun menu() {
        if (!granted()) {
            startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", packageName, null))); return
        }
        val s = WatchService.instance ?: return begin()
        val patrol = s.prefs.getBoolean("patrol", true)
        val items = listOf<Pair<String, () -> Unit>>(
            (if (s.link.address == null) "Connect a Biscuit" else "Disconnect the Biscuit") to { if (s.link.address == null) pick(s) else s.choose(null) },
            (if (Engine.wardriving) "Stop wardriving" else "Start wardriving") to { val on = !Engine.wardriving; Engine.post { Native.wardrive(on) } },
            (if (patrol) "Turn off deauth watch" else "Turn on deauth watch") to {
                s.prefs.edit().putBoolean("patrol", !patrol).apply(); Native.biscuitPatrol(!patrol)
            },
            "Wi-Fi channels" to { startActivity(Intent(this, ChannelActivity::class.java)) },
            "Save logs to Downloads" to { export() },
            (if (prefs.getBoolean("hide", true)) "Show unsupported settings" else "Hide unsupported settings") to {
                val hide = !prefs.getBoolean("hide", true)
                prefs.edit().putBoolean("hide", hide).apply(); Native.hideUnsupported(hide)
            },
            (if (original()) "Use the new app art" else "Use the original app art") to { swapArt() },
            "About" to { about() },
            "Stop SquachWatch" to { stopService(Intent(this, WatchService::class.java)); finish() },
        )
        AlertDialog.Builder(this).setItems(items.map { it.first }.toTypedArray()) { _, i -> items[i].second() }.show()
    }

    private fun original() = prefs.getString("art", "original") == "original"
    /** The bar in SquachWatch's own look, or this app's. The screen below is always the firmware's. */
    private fun dress() {
        val old = original()
        strip.setBackgroundColor(if (old) Color.rgb(33, 36, 82) else Color.rgb(26, 16, 51))
        strip.setTextColor(if (old) Color.rgb(0, 255, 255) else Color.WHITE)
        strip.typeface = if (old) android.graphics.Typeface.create(android.graphics.Typeface.MONOSPACE, android.graphics.Typeface.BOLD) else android.graphics.Typeface.DEFAULT
    }
    /** The home screen icon is which of the two launcher entries in the manifest is switched on. */
    private fun swapArt() {
        val old = !original()
        prefs.edit().putString("art", if (old) "original" else "new").apply()
        dress()
        fun entry(name: String, on: Boolean) = packageManager.setComponentEnabledSetting(
            android.content.ComponentName(this, "app.squachbiscuit.$name"),
            if (on) PackageManager.COMPONENT_ENABLED_STATE_ENABLED else PackageManager.COMPONENT_ENABLED_STATE_DISABLED,
            PackageManager.DONT_KILL_APP)
        entry("OriginalIcon", old); entry("NewIcon", !old)
        Toast.makeText(this, "The home screen icon changes in a few seconds. You may need to add it to your home screen again.", Toast.LENGTH_LONG).show()
    }

    /**
     * Fills in as Biscuits turn up, and says what is in the way if none do. Never picked for the person: the nearest Biscuit
     * may be somebody else's.
     */
    private fun pick(s: WatchService) {
        val pad = (20 * resources.displayMetrics.density).toInt()
        val say = TextView(this).apply { textSize = 15f; setPadding(pad, pad / 2, pad, pad / 2) }
        val rows = ArrayAdapter<String>(this, android.R.layout.simple_list_item_1)
        var shown = emptyList<PhoneRadio.Found>()
        var allPaired = false
        val list = ListView(this).apply { adapter = rows }
        val body = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; addView(say); addView(list) }
        val started = s.radio.adverts
        val d = AlertDialog.Builder(this).setTitle("Which Biscuit is yours?").setView(body)
            .setNegativeButton("Close", null).setNeutralButton("All paired", null).create()
        list.setOnItemClickListener { _, _, i, _ -> shown.getOrNull(i)?.let { s.choose(it.address); d.dismiss() } }
        val look = object : Runnable {
            override fun run() {
                if (WatchService.instance !== s) { d.dismiss(); return }
                val found = (s.radio.biscuits() + if (allPaired) s.radio.paired() else emptyList()).distinctBy { it.address }
                if (found.map { it.address + it.how } != shown.map { it.address + it.how }) {
                    shown = found
                    rows.clear(); rows.addAll(found.map { "${it.name}\n${it.address}, ${it.how}" })
                }
                val heard = s.radio.adverts - started
                say.text = when {
                    !getSystemService(BluetoothManager::class.java).adapter.isEnabled -> "Bluetooth is off. Turn it on."
                    found.isNotEmpty() -> "Close Biscuit Manager first, so the two apps do not give it different orders."
                    !getSystemService(LocationManager::class.java).isLocationEnabled ->
                        "Location is off. Android hides nearby Bluetooth devices from this app until it is on (swipe down, Location)."
                    s.radio.trouble.isNotEmpty() -> s.radio.trouble
                    else -> "Looking. Heard $heard Bluetooth signals, none from a Biscuit yet.\n\nForce-stop Biscuit Manager, then " +
                        "switch the Biscuit off and on. If it is paired under another name, tap All paired."
                }
                main.postDelayed(this, 1_000)
            }
        }
        d.setOnDismissListener { main.removeCallbacks(look) }
        d.show()
        d.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener { allPaired = !allPaired; main.removeCallbacks(look); look.run() }
        look.run()
    }

    private fun export() {
        val files = Engine.cardDir(this).listFiles { f -> f.isFile && (f.name.endsWith(".csv") || f.name.endsWith(".log")) }.orEmpty()
        Thread {
            var n = 0
            for (f in files) {
                val uri = contentResolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, ContentValues().apply {
                    put(MediaStore.Downloads.DISPLAY_NAME, f.name)
                    put(MediaStore.Downloads.MIME_TYPE, if (f.extension == "csv") "text/csv" else "text/plain")
                    put(MediaStore.Downloads.RELATIVE_PATH, "Download/SquachWatch")
                }) ?: continue
                try { contentResolver.openOutputStream(uri)?.use { o -> f.inputStream().use { it.copyTo(o) } }; n++ }
                catch (e: java.io.IOException) { contentResolver.delete(uri, null, null) }
            }
            runOnUiThread { Toast.makeText(this, if (files.isEmpty()) "No logs yet" else "Saved $n of ${files.size} files to Downloads/SquachWatch", Toast.LENGTH_LONG).show() }
        }.start()
    }

    private fun about() {
        AlertDialog.Builder(this).setTitle("SquachWatch for Biscuit ${BuildConfig.VERSION_NAME}")
            .setMessage("Unofficial. Runs the SquachWatch-CYD firmware by skizzophrenic, with a Biscuit as its radio. Only its settings screens are adjusted, to hide what a phone cannot do. Squachy and the original icon are SquachWatch's art.\n\n" +
                "Free software under the GNU GPL v3, with no warranty.\n\nApp source: github.com/MethOS-32bit/Squackwatch-biscuit-\n" +
                "Firmware source: github.com/skizzophrenic/SquachWatch-CYD\n\nA detection is a guess from radio signatures, not proof.")
            .setPositiveButton("Close", null).show()
    }

    override fun surfaceCreated(h: SurfaceHolder) {}
    override fun surfaceChanged(h: SurfaceHolder, f: Int, w: Int, hgt: Int) = Engine.attach(h, w, hgt)
    override fun surfaceDestroyed(h: SurfaceHolder) = Engine.detach()
}
