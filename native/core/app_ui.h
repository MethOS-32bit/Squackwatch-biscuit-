// The few places the firmware's settings screens are told they run in this app.
// CMakeLists.txt puts calls to these into a build-time copy of ui_settings.cpp
// and ui_settings_grid.inc; firmware/ itself is not edited.
#pragma once
#include "ui_settings.h"
bool appHides(SettingsRow r);    // a setting that can do nothing on a phone, while the app is hiding those
bool appHiding();
void appTool(int which);         // a RADIO TOOLS button: 1 HUMAN SENSING, 2 WIFI CHANNELS
