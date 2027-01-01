package app.squachbiscuit

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Rect
import android.os.SystemClock
import android.util.Log
import android.view.SurfaceHolder
import java.io.File
import java.util.concurrent.ConcurrentLinkedQueue

/** The one thread the firmware runs on, and the picture it draws. Lives as long as the process: the firmware starts once. */
object Engine {
    private class Touch(val down: Boolean, val x: Float, val y: Float)

    private val tasks = ConcurrentLinkedQueue<() -> Unit>()
    private val touches = ConcurrentLinkedQueue<Touch>()
    private val surfaceLock = Any()
    private var surface: SurfaceHolder? = null
    private var viewW = 0
    private var viewH = 0
    private val dest = Rect()
    private val paint = Paint().apply { isFilterBitmap = false }   // square pixels, as on the board
    private var thread: Thread? = null
    @Volatile private var running = false
    @Volatile var wardriving = false; private set
    /** Called on the engine's thread with what was caught. */
    @Volatile var onCatch: ((String) -> Unit)? = null
    /** A button under the firmware's RADIO TOOLS: 1 HUMAN SENSING, 2 CHANNELS. */
    @Volatile var onTool: ((Int) -> Unit)? = null

    fun cardDir(c: Context): File = (c.getExternalFilesDir(null) ?: c.filesDir).resolve("SquachWatch").apply { mkdirs() }

    @Synchronized fun start(c: Context) {
        running = true
        if (thread?.isAlive == true) return
        val app = c.applicationContext
        thread = Thread({ run(app) }, "squachwatch").apply { start() }
    }
    fun pause() { running = false }
    fun post(f: () -> Unit) { tasks.add(f) }

    fun attach(h: SurfaceHolder, w: Int, hgt: Int) {
        synchronized(surfaceLock) { surface = h; viewW = w; viewH = hgt }
        post { val (a, b) = panel(w, hgt); if (a != Native.width() || b != Native.height()) Native.resize(a, b) }
    }
    /** After this returns nothing draws on the surface. */
    fun detach() = synchronized(surfaceLock) { surface = null }

    fun touch(down: Boolean, x: Float, y: Float) { touches.add(Touch(down, x, y)) }

    /** 240 across, as a CYD held upright, and as tall as the phone's shape makes it. */
    private fun panel(w: Int, h: Int): Pair<Int, Int> {
        if (w <= 0 || h <= 0) return 240 to 480
        val long = (240f * maxOf(w, h) / minOf(w, h)).toInt().coerceIn(320, 560)
        return if (w < h) 240 to long else long to 240
    }

    private fun run(c: Context) {
        val (w, h) = synchronized(surfaceLock) { panel(viewW, viewH) }
        Native.start(c.filesDir.path, cardDir(c).path, w, h)
        Native.clock(System.currentTimeMillis() / 1000)
        var last = SystemClock.elapsedRealtime()
        var clockAt = last
        var seq = Native.alertSeq()
        var held = false
        var bitmap: Bitmap? = null
        while (true) {
            if (!running) { Thread.sleep(200); last = SystemClock.elapsedRealtime(); continue }
            val t = SystemClock.elapsedRealtime()
            while (true) (tasks.poll() ?: break)()
            // One press or release a pass: a quick tap would otherwise come and go unseen.
            while (true) {
                val e = touches.poll() ?: break
                val x = if (dest.width() > 0) ((e.x - dest.left) * Native.width() / dest.width()).toInt() else 0
                val y = if (dest.height() > 0) ((e.y - dest.top) * Native.height() / dest.height()).toInt() else 0
                Native.touch(e.down, x.coerceIn(0, Native.width() - 1), y.coerceIn(0, Native.height() - 1))
                if (e.down != held) { held = e.down; break }
            }
            if (t - clockAt > 60_000) { clockAt = t; Native.clock(System.currentTimeMillis() / 1000) }
            Native.step((t - last).toInt())
            last = t
            wardriving = Native.wardriving()
            val tool = Native.takeTool()
            if (tool != 0) onTool?.invoke(tool)
            val s = Native.alertSeq()
            if (s != seq) { seq = s; onCatch?.invoke(String(Native.latest(), Charsets.UTF_8)) }

            val b = bitmap?.takeIf { it.width == Native.width() && it.height == Native.height() }
                ?: Bitmap.createBitmap(Native.width(), Native.height(), Bitmap.Config.RGB_565).also { bitmap = it }
            val drawn = synchronized(surfaceLock) { surface?.let { draw(it, b) } ?: false }
            val spare = (if (drawn) 33L else 50L) - (SystemClock.elapsedRealtime() - t)
            if (spare > 0) Thread.sleep(spare)
        }
    }

    private fun draw(h: SurfaceHolder, b: Bitmap): Boolean {
        if (!h.surface.isValid || !Native.frame(b)) return false
        val canvas = try { h.lockHardwareCanvas() } catch (e: IllegalStateException) { Log.w("Engine", "surface busy", e); null } ?: return false
        try {
            val k = minOf(canvas.width.toFloat() / b.width, canvas.height.toFloat() / b.height)
            val w = (b.width * k).toInt(); val hgt = (b.height * k).toInt()
            dest.set((canvas.width - w) / 2, (canvas.height - hgt) / 2, (canvas.width + w) / 2, (canvas.height + hgt) / 2)
            canvas.drawColor(Color.BLACK)
            canvas.drawBitmap(b, null, dest, paint)
        } finally { h.unlockCanvasAndPost(canvas) }
        return true
    }
}
