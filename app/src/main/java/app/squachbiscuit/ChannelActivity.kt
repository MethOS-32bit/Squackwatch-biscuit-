package app.squachbiscuit

import android.app.Activity
import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.View
import android.view.WindowManager
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.TextView

class Net(val channel: Int, val rssi: Int, val age: Int, val name: String)

/** Which Wi-Fi channels are busy, from the networks the Biscuit already reports. Detection carries on underneath. */
class ChannelActivity : Activity() {
    private val main = Handler(Looper.getMainLooper())
    private var fiveGhz = false
    private var shown = ""
    private lateinit var say: TextView
    private lateinit var graph: Graph
    private lateinit var rows: ArrayAdapter<String>
    private lateinit var band24: Button
    private lateinit var band5: Button

    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        fiveGhz = b?.getBoolean("five") ?: false
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        val dp = resources.displayMetrics.density
        val pad = (12 * dp).toInt()
        say = TextView(this).apply { textSize = 15f; setTextColor(Color.WHITE); setPadding(pad, pad / 2, pad, pad / 2) }
        graph = Graph(this)
        rows = ArrayAdapter(this, android.R.layout.simple_list_item_1)
        band24 = Button(this).apply { isAllCaps = false; text = "2.4 GHz"; setOnClickListener { fiveGhz = false; show() } }
        band5 = Button(this).apply { isAllCaps = false; text = "5 GHz"; setOnClickListener { fiveGhz = true; show() } }
        fun share(w: Float) = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, w)
        fun tall(w: Float) = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, w)
        setContentView(LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            fitsSystemWindows = true
            setBackgroundColor(Color.rgb(10, 8, 24))
            addView(LinearLayout(context).apply {
                addView(Button(context).apply { isAllCaps = false; text = "Back"; setOnClickListener { finish() } }, share(1f))
                addView(band24, share(1f)); addView(band5, share(1f))
            })
            addView(say)
            addView(graph, tall(3f))
            addView(ListView(context).apply { adapter = rows }, tall(2f))
        })
    }
    override fun onSaveInstanceState(o: Bundle) { o.putBoolean("five", fiveGhz); super.onSaveInstanceState(o) }
    override fun onStart() { super.onStart(); main.post(tick) }
    override fun onStop() { main.removeCallbacks(tick); super.onStop() }
    private val tick = object : Runnable { override fun run() { show(); main.postDelayed(this, 1_000) } }

    private fun show() {
        val raw = String(Native.networks(), Charsets.UTF_8)
        val linked = WatchService.instance?.link?.ready == true
        val now = "$fiveGhz $linked $raw"
        if (now == shown) return
        shown = now
        val all = raw.lines().mapNotNull { l ->
            val f = l.split(",", limit = 4)
            if (f.size < 4) null else Net(f[0].toIntOrNull() ?: 0, f[1].toIntOrNull() ?: -100, f[2].toIntOrNull() ?: 0, f[3].ifBlank { "(hidden)" })
        }
        val (high, low) = all.partition { it.channel > 14 }
        val nets = if (fiveGhz) high else low
        band24.text = "2.4 GHz (${low.size})"; band5.text = "5 GHz (${high.size})"
        band24.isEnabled = fiveGhz; band5.isEnabled = !fiveGhz      // the one showing is greyed
        say.text = when {
            !linked && all.isEmpty() -> "Connect your Biscuit to see Wi-Fi channels. The phone cannot hear them for this app."
            nets.isEmpty() -> "Nothing on ${if (fiveGhz) "5" else "2.4"} GHz in the last 2 minutes."
            fiveGhz -> {
                val busy = nets.groupBy { it.channel }.maxByOrNull { it.value.size }!!
                "Most used: channel ${busy.key}, ${busy.value.size} network${if (busy.value.size == 1) "" else "s"}"
            }
            else -> "Quietest of 1, 6 and 11: channel ${Native.quietest24()}"
        }
        graph.set(nets, fiveGhz)
        rows.setNotifyOnChange(false)
        rows.clear()
        rows.addAll(nets.map { "${it.name}\nChannel ${it.channel}, ${it.rssi} dBm, ${if (it.age < 3) "now" else "${it.age} s ago"}" })
        rows.notifyDataSetChanged()
    }

    /** 2.4 GHz as humps, since networks there spill over their neighbours; 5 GHz as bars, one per channel in use. */
    private class Graph(c: Context) : View(c) {
        private var nets = emptyList<Net>()
        private var five = false
        private val dp = resources.displayMetrics.density
        private val line = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; strokeWidth = 2 * dp }
        private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
        private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(200, 200, 220); textSize = 12 * dp; textAlign = Paint.Align.CENTER }
        private val path = Path()

        fun set(n: List<Net>, f: Boolean) {
            nets = n; five = f
            contentDescription = "Graph of ${n.size} networks by channel"
            invalidate()
        }
        override fun onDraw(c: Canvas) {
            val left = 36 * dp; val right = width - 10 * dp; val top = 18 * dp; val floor = height - 24 * dp
            fun y(rssi: Int) = floor - (floor - top) * ((rssi + 100).coerceIn(2, 70) / 70f)
            line.color = Color.rgb(45, 42, 70)
            for (r in listOf(-90, -70, -50)) { c.drawLine(left, y(r), right, y(r), line); c.drawText("$r", left / 2, y(r) + 4 * dp, text) }
            if (!five) {
                val step = (right - left) / 17f
                fun x(ch: Int) = left + (ch + 1.5f) * step
                for (ch in 1..14) c.drawText("$ch", x(ch), height - 7 * dp, text)
                for (n in nets.asReversed()) {             // the strongest last, on top
                    val hue = (n.channel * 47 % 360).toFloat()
                    path.reset()
                    path.moveTo(x(n.channel) - 2 * step, floor)
                    path.cubicTo(x(n.channel) - 1.4f * step, 2 * y(n.rssi) - floor + (floor - y(n.rssi)) * 0.667f,
                        x(n.channel) + 1.4f * step, 2 * y(n.rssi) - floor + (floor - y(n.rssi)) * 0.667f, x(n.channel) + 2 * step, floor)
                    fill.color = Color.HSVToColor(50, floatArrayOf(hue, 0.7f, 1f)); c.drawPath(path, fill)
                    line.color = Color.HSVToColor(floatArrayOf(hue, 0.6f, 1f)); c.drawPath(path, line)
                }
                for (n in nets.take(4)) c.drawText(n.name.take(12), x(n.channel), y(n.rssi) - 4 * dp, text)
            } else {
                val by = nets.groupBy { it.channel }.toSortedMap()
                if (by.isEmpty()) return
                val step = (right - left) / maxOf(by.size, 6)
                by.entries.forEachIndexed { i, (ch, on) ->
                    val x = left + (i + 0.5f) * step; val t = y(on.maxOf { it.rssi })
                    fill.color = Color.HSVToColor(floatArrayOf((ch * 47 % 360).toFloat(), 0.6f, 1f))
                    c.drawRect(x - step * 0.35f, t, x + step * 0.35f, floor, fill)
                    c.drawText("${on.size}", x, t - 4 * dp, text)
                    c.drawText("$ch", x, height - 7 * dp, text)
                }
            }
        }
    }
}
