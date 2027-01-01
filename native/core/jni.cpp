#include "core.h"
#include <android/bitmap.h>
#include <jni.h>
#include <cstring>
#include <vector>
#define FN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_app_squachbiscuit_Native_##name

FN(void, start)(JNIEnv* e, jobject, jstring priv, jstring card, jint w, jint h) {
    const char* p = e->GetStringUTFChars(priv, nullptr);
    const char* c = e->GetStringUTFChars(card, nullptr);
    sq_start(p, c, w, h);
    e->ReleaseStringUTFChars(priv, p);
    e->ReleaseStringUTFChars(card, c);
}
FN(void, step)(JNIEnv*, jobject, jint ms) { sq_step((uint32_t)(ms < 0 ? 0 : ms)); }
FN(void, touch)(JNIEnv*, jobject, jboolean down, jint x, jint y) { sq_touch(down, x, y); }
FN(void, resize)(JNIEnv*, jobject, jint w, jint h) { sq_resize(w, h); }
FN(jint, width)(JNIEnv*, jobject) { return sq_width(); }
FN(jint, height)(JNIEnv*, jobject) { return sq_height(); }
FN(jboolean, frame)(JNIEnv* e, jobject, jobject bmp) {
    AndroidBitmapInfo i;
    void* px = nullptr;
    if (AndroidBitmap_getInfo(e, bmp, &i) != 0 || i.format != ANDROID_BITMAP_FORMAT_RGB_565 ||
        (int)i.width != sq_width() || (int)i.height != sq_height() || AndroidBitmap_lockPixels(e, bmp, &px) != 0) return false;
    sq_frame((uint16_t*)px, i.stride);
    AndroidBitmap_unlockPixels(e, bmp);
    return true;
}
FN(void, clock)(JNIEnv*, jobject, jlong epoch) { sq_clock(epoch); }
FN(void, say)(JNIEnv* e, jobject, jstring s) {
    const char* c = e->GetStringUTFChars(s, nullptr);
    sq_say(c);
    e->ReleaseStringUTFChars(s, c);
}
FN(void, wardrive)(JNIEnv*, jobject, jboolean on) { sq_wardrive(on); }
FN(jboolean, wardriving)(JNIEnv*, jobject) { return sq_wardriving(); }
FN(jint, alertSeq)(JNIEnv*, jobject) { return (jint)sq_alert_seq(); }
// Bytes, not a jstring: a device's name can be any bytes at all.
FN(jbyteArray, latest)(JNIEnv* e, jobject) {
    const char* s = sq_latest();
    const jsize n = (jsize)strlen(s);
    jbyteArray a = e->NewByteArray(n);
    if (a) e->SetByteArrayRegion(a, 0, n, (const jbyte*)s);
    return a;
}
FN(void, biscuitConnected)(JNIEnv*, jobject) { sq_biscuit_connected(); }
FN(void, biscuitDisconnected)(JNIEnv*, jobject) { sq_biscuit_disconnected(); }
FN(void, biscuitPatrol)(JNIEnv*, jobject, jboolean on) { sq_biscuit_patrol(on); }
static std::vector<uint8_t> bytes(JNIEnv* e, jbyteArray a) {
    std::vector<uint8_t> v((size_t)e->GetArrayLength(a));
    if (!v.empty()) e->GetByteArrayRegion(a, 0, (jsize)v.size(), (jbyte*)v.data());
    return v;
}
FN(void, biscuitReceived)(JNIEnv* e, jobject, jbyteArray a) {
    const std::vector<uint8_t> v = bytes(e, a);
    sq_biscuit_received(v.data(), v.size());
}
FN(jstring, biscuitNext)(JNIEnv* e, jobject, jlong epoch) {
    char b[128];
    return sq_biscuit_next(epoch, b, sizeof b) ? e->NewStringUTF(b) : nullptr;
}
FN(jbyteArray, biscuitStatus)(JNIEnv* e, jobject) {
    char b[200];
    sq_biscuit_status(b, sizeof b);
    const jsize n = (jsize)strlen(b);
    jbyteArray a = e->NewByteArray(n);
    if (a) e->SetByteArrayRegion(a, 0, n, (const jbyte*)b);
    return a;
}
FN(void, phoneAdvert)(JNIEnv* e, jobject, jbyteArray mac, jint type, jint rssi, jbyteArray adv) {
    const std::vector<uint8_t> m = bytes(e, mac), a = bytes(e, adv);
    if (m.size() == 6) sq_phone_advert(m.data(), type, rssi, a.data(), a.size());
}
FN(void, location)(JNIEnv*, jobject, jdouble lat, jdouble lon, jdouble alt, jdouble speed, jdouble bearing, jdouble acc,
                   jint sats, jlong epoch) { sq_location(lat, lon, alt, speed, bearing, acc, sats, epoch); }
FN(void, hideUnsupported)(JNIEnv*, jobject, jboolean on) { sq_hide_unsupported(on); }
FN(jint, takeTool)(JNIEnv*, jobject) { return sq_take_tool(); }
FN(jint, quietest24)(JNIEnv*, jobject) { return sq_quietest24(); }
FN(jbyteArray, networks)(JNIEnv* e, jobject) {
    std::vector<char> b(16384);
    const jsize n = (jsize)sq_networks(b.data(), b.size());
    jbyteArray a = e->NewByteArray(n);
    if (a) e->SetByteArrayRegion(a, 0, n, (const jbyte*)b.data());
    return a;
}
