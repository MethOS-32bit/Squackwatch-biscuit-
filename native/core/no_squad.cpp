// The firmware always builds its squad screens, but a squad needs the board to
// transmit and this app only listens. So the cipher says no to everything:
// nothing can look encrypted that is not.
#include "meshcrypto.h"
#include <cstring>
namespace {
bool derive(const char*, size_t, const uint8_t*, size_t, uint32_t, uint8_t*) { return false; }
bool setKey(const uint8_t*) { return false; }
bool seal(const uint8_t*, const uint8_t*, size_t, const uint8_t*, size_t, uint8_t*, uint8_t*) { return false; }
bool open(const uint8_t*, const uint8_t*, size_t, const uint8_t*, size_t, const uint8_t*, uint8_t*) { return false; }
const MeshMsg::Crypto NONE = {derive, setKey, seal, open};
}
namespace MeshCrypto {
const MeshMsg::Crypto& impl() { return NONE; }
bool selfTest() { return false; }
void sha256(const uint8_t*, size_t, uint8_t out[32]) { memset(out, 0, 32); }
bool dhKeypair(uint8_t*, uint8_t*) { return false; }
bool dhShared(const uint8_t*, const uint8_t*, uint8_t*) { return false; }
void dhSessionKey(const uint8_t*, uint8_t* key) { memset(key, 0, MeshMsg::KEY_LEN); }
uint16_t dhCode(const uint8_t*, const uint8_t*) { return 0; }
}
