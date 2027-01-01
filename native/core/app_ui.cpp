#include "app_ui.h"
#include "core.h"
#include <atomic>
static std::atomic<bool> s_hide{true};
static std::atomic<int>  s_tool{0};
bool appHiding() { return s_hide; }
bool appHides(SettingsRow r) {
    if (!s_hide) return false;
    switch (r) {
        // The board's own parts: its backlight, LED, panel, touch sheet, battery and clock speed.
        case SettingsRow::BRIGHTNESS: case SettingsRow::INVERT: case SettingsRow::RGB_SWAP: case SettingsRow::CHECK_COLORS:
        case SettingsRow::CALIBRATE: case SettingsRow::STATUS_LIGHT: case SettingsRow::LAVA_LAMP: case SettingsRow::BOARD_BATTERY:
        case SettingsRow::POWER_SAVER: case SettingsRow::CHARGE_MODE:
        // Its WiFi connection: updates and headlines. The APK updates the app, and the logs are saved from the app's menu.
        case SettingsRow::UPDATE_FIRMWARE: case SettingsRow::UPDATE_CHECK: case SettingsRow::WIFI_NETWORKS: case SettingsRow::NEWS_FEED:
        case SettingsRow::SHARE_LOGS: case SettingsRow::WD_UPLOAD: case SettingsRow::WD_AUTO: case SettingsRow::WD_KEY: case SettingsRow::WD_LAST:
        // Squads, which need it to transmit.
        case SettingsRow::SQUACHMESH: case SettingsRow::SQUACHY_NAME: case SettingsRow::DESK_SQUAD: case SettingsRow::DESK_CROWD:
        case SettingsRow::DESK_VISIT:
            return true;
        default: return false;
    }
}
void appTool(int w) { s_tool = w; }
void sq_hide_unsupported(bool on) { s_hide = on; }
int  sq_take_tool() { return s_tool.exchange(0); }
