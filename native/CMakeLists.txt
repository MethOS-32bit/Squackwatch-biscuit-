cmake_minimum_required(VERSION 3.22)
project(squachbiscuit CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(FW ${CMAKE_CURRENT_SOURCE_DIR}/../firmware)
set(CM0 ${FW}/cardputer-zero/src/cm0)
if(NOT EXISTS ${FW}/src/main.cpp)
  message(FATAL_ERROR "firmware/ is empty. Run: git submodule update --init --depth 1")
endif()

# The firmware's own sources, as its emulator (sim/Makefile) and its Linux port
# (cardputer-zero/Makefile) list them. Only the settings screens are changed, further down.
set(NAMES
  main cap_touch touch_cal detection sd_log
  theme art_shelf alley_bg outfit_pack art_packs gnss squachy squachmesh mesh goblin december encounters
  meshmsg emote_script crowd_bench meshwords meshtalk meshtutor ui_phone qwerty ui_meshmenu ui_meshwarn ui_ask
  ui_beaconwarn security ui_security ui_squad ui_meshphrase ui_meshcompose settings sound_kit lora_myname
  signatures remote_id clock draw_band blackbox fastmem log_index bingo ui_bingo dex regulars watch_list
  detection_watch places notices ui_dex detection_info info_card device_info idle_events ui_clear ui_power
  ui_light status_light pet ui_log ui_alert alert_skin alert_skin_roles tag_ring ui_settings ui_boot
  ui_colorcheck ui_diagnostics ui_desk ui_signal theater news_feed show_memory ui_zone ui_diary daily_recap
  ui_hunt ui_spectrum spectrum_model spectrum_sigs ui_outfit ui_outfit_unlock ignore_list ui_ignorelist
  ui_watchlist ui_notice ui_busy ui_battery say_hi ui_sayhi plain_words police_card card_text ui_detfilter
  ui_rawscan ui_watchalert ui_update ui_nudge ui_squadupdate ui_invite ui_wifipass ui_keys ui_sysprops
  ui_wifinets ui_logshare log_share frame_push ui_serious frame_prof fast_sprite wardrive_fmt wifi_auth
  wardrive_seen wardrive_sd sd_row save_file store_room sd_save sound my_alerts ui_myalerts ui_cryptid_guide)
list(TRANSFORM NAMES PREPEND ${FW}/src/ OUTPUT_VARIABLE FW_SRCS)
list(TRANSFORM FW_SRCS APPEND .cpp)
list(REMOVE_ITEM FW_SRCS ${FW}/src/ui_settings.cpp)

# The Linux port's "no updates here" answers, naming this app instead of that board.
file(READ ${CM0}/ota_cm0.cpp OTA)
string(REPLACE "FEATURE COMING SOON. Updates are not on the Cardputer Zero yet. Nothing was changed."
               "Not in the app: install a newer APK instead. Nothing was changed." OTA "${OTA}")
string(REPLACE "return \"cardputer-zero\"" "return \"android\"" OTA "${OTA}")
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/ota_app.cpp CONTENT "${OTA}")

# The settings screens, copied with the lines changed that have to know about a
# phone (core/app_ui.h). A line that is no longer there stops the build, so a
# newer firmware cannot quietly lose one.
function(patched NAME)
  file(READ ${FW}/src/${NAME} TEXT)
  math(EXPR LAST "${ARGC} - 2")
  foreach(I RANGE 1 ${LAST} 2)
    math(EXPR J "${I} + 1")
    set(OLD "${ARGV${I}}")
    string(FIND "${TEXT}" "${OLD}" AT)
    if(AT EQUAL -1)
      message(FATAL_ERROR "${NAME} no longer has: ${OLD}")
    endif()
    string(REPLACE "${OLD}" "${ARGV${J}}" TEXT "${TEXT}")
  endforeach()
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/new/${NAME} "${TEXT}")
  configure_file(${CMAKE_CURRENT_BINARY_DIR}/new/${NAME} ${CMAKE_CURRENT_BINARY_DIR}/gen/${NAME} COPYONLY)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FW}/src/${NAME})
endfunction()
patched(ui_settings.cpp
  "static bool rowHere(SettingsRow r) {" "#include \"app_ui.h\"\nstatic bool rowHere(SettingsRow r) {\n    if (appHides(r)) return false;")
patched(ui_settings_grid.inc
  "if (c == SQUAD) { if (SQUACH_MESH) out" "if (c == SQUAD) { if (!appHiding()) out"
  "if (GRID_SENSE) out[n++] = R_SENSE" "if (!appHiding()) out[n++] = R_SENSE"
  "\"HUMAN SENSING\", \"SPECTRUM\" }" "\"HUMAN SENSING\", \"CHANNELS\" }"
  "!GRID_SENSE || (GRID_SPEC && (s_nowMs / 2500) & 1) ? \"SPECTRUM\" : \"HUMAN SENSING\"" "\"WIFI CHANNELS\""
  "                \"SENSING\"," "                \"WIFI\","
  "                \"SPECTRUM\"," "                \"CHANNELS\","
  "GRID_SENSE && GRID_SPEC ? \"SENSE, SPECTRUM >\"" "true ? \"CHANNELS >\""
  "\"SEE THE AIRWAVES\"" "\"WHICH ARE BUSY\""
  "\"Alerts pause while one of these is open\"" "\"Alerts carry on while this is open\""
  "\"Alerts pause while these are open\"" "\"Alerts carry on\""
  "        if (c == M_RADIO) { s_sheet" "        if (c == R_SENSE) { appTool(1); return SettingsRow::NONE; }\n        if (c == R_SPEC) { appTool(2); return SettingsRow::NONE; }\n        if (c == M_RADIO) { s_sheet")

execute_process(COMMAND git -C ${FW} rev-parse --short HEAD OUTPUT_VARIABLE FW_REV OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT FW_REV)
  set(FW_REV unknown)
endif()

add_library(squachcore STATIC
  ${FW_SRCS}
  ${FW}/src/alley/alley_cat.cpp ${FW}/src/alley/alley_mode.cpp
  core/boot_screen.cpp
  ${CM0}/radio_stub/radio_stub.cpp ${CM0}/prefs_store.cpp ${CM0}/sd_card.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/ota_app.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/gen/ui_settings.cpp core/app_ui.cpp
  core/core.cpp core/feed.cpp core/biscuit.cpp core/user_fs.cpp core/speaker.cpp core/no_squad.cpp)
set_target_properties(squachcore PROPERTIES POSITION_INDEPENDENT_CODE ON)
# First match wins: our shims, then the Linux port's, then the emulator's.
target_include_directories(squachcore PUBLIC core shim
  ${CM0}/sys_shim ${CM0}/radio_stub ${CM0} ${FW}/sim ${FW}/include ${FW}/src)
target_compile_options(squachcore PUBLIC
  "SHELL:-include ${CM0}/sys_shim/arduino_cm0.h" "SHELL:-include ${FW}/include/cyd_user_setup.h" -w)
# The flags of a 2.8" CYD with a GPS. SQUACHSIM: no pins, no chips. The screens
# for squads come with SQUACH_MESH and cannot be left out; core/no_squad.cpp.
target_compile_definitions(squachcore PUBLIC SQUACH_MESH=1 SQUACHSIM=1 SQW_LOG_SHARE=0 SQW_SAY_HI=0
  CYD_GPS=1 BOOT_SIGNAL=1 FIRMWARE_VERSION="${FW_REV}")
find_package(Threads REQUIRED)
target_link_libraries(squachcore PUBLIC Threads::Threads)

if(ANDROID)
  add_library(squachbiscuit SHARED core/jni.cpp)
  target_link_libraries(squachbiscuit squachcore aaudio jnigraphics log)
else()
  enable_testing()
  add_executable(biscuit_test test/biscuit_test.cpp core/biscuit.cpp)
  target_include_directories(biscuit_test PRIVATE core)
  add_executable(app_test test/app_test.cpp)
  target_link_libraries(app_test squachcore)
  add_test(NAME biscuit COMMAND biscuit_test)
  add_test(NAME app COMMAND app_test ${CMAKE_CURRENT_BINARY_DIR})
endif()
