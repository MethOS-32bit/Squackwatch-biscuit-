package app.squachbiscuit

import android.graphics.Bitmap

/** native/core/core.h. The first group belongs to [Engine]'s thread; the second may be called from any. */
object Native {
    init { System.loadLibrary("squachbiscuit") }

    external fun start(privateDir: String, cardDir: String, w: Int, h: Int)
    external fun step(ms: Int)
    external fun touch(down: Boolean, x: Int, y: Int)
    external fun resize(w: Int, h: Int)
    external fun width(): Int
    external fun height(): Int
    external fun frame(into: Bitmap): Boolean
    external fun clock(epoch: Long)
    external fun say(line: String)
    external fun wardrive(on: Boolean)
    external fun wardriving(): Boolean
    external fun alertSeq(): Int
    external fun latest(): ByteArray

    external fun hideUnsupported(on: Boolean)
    external fun takeTool(): Int
    /** "channel,rssi,seconds ago,name" a line, strongest first. */
    external fun networks(): ByteArray
    external fun quietest24(): Int
    external fun biscuitConnected()
    external fun biscuitDisconnected()
    external fun biscuitPatrol(on: Boolean)
    external fun biscuitReceived(data: ByteArray)
    external fun biscuitNext(epoch: Long): String?
    external fun biscuitStatus(): ByteArray
    external fun phoneAdvert(mac: ByteArray, addressType: Int, rssi: Int, advert: ByteArray)
    external fun location(lat: Double, lon: Double, alt: Double, speed: Double, bearing: Double, accuracy: Double, satellites: Int, epoch: Long)
}
