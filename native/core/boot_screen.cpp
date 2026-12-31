// The boot intro, as firmware/sim/updater_screen_sim.cpp builds it; that file
// brings its own FreeRTOS names, which clash with the real ones used here.
#include <algorithm>
using std::min; using std::max;
#include "updater_screen.cpp"
