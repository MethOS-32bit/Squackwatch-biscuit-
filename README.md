# SquachWatch for Biscuit

An Android app that runs [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD) on your phone, with a
[Biscuit](https://codehedge.github.io/Biscuit-Wiki/) Ultra, Pro or DIY as its radio in place of a Cheap Yellow Display.
Unofficial: not made or endorsed by either project.

**Status: early.** The tests feed text in the Biscuit's documented format to the real firmware, and the app is started on an
emulator. It has not been tested with a physical Biscuit yet.

## Install

Needs Android 10 or later.

1. Signed in to GitHub, open **Actions**, the newest green **Build** run, and download **SquachWatch-Biscuit** under Artifacts.
   (**Run workflow** on that page also puts the APK on the public Releases page.)
2. Unzip it, open `SquachWatch-Biscuit.apk` and allow the install.
3. Close Biscuit Manager (force-stop it if your Biscuit does not show up), and have Bluetooth and Location switched on.
4. Open the app, tap the bar at the top, then **Connect a Biscuit**, and choose yours. It is remembered.

## What detects what

| | Biscuit | Phone's own Bluetooth |
|---|---|---|
| Wi-Fi names and makers, 2.4 and 5 GHz (Flock, Ring, cameras, evil twins) | yes | no |
| Flock over Bluetooth | yes | yes |
| AirTags, skimmer modules, anything known by name or maker's data | yes | yes |
| Smart glasses, Tile, Google trackers, drones (known by service UUID) | not in its documented text | yes, with the screen on |
| Deauth floods | ten seconds in each minute, with **deauth watch** on | no |

- Deauth watch pauses everything else on the Biscuit for those ten seconds. Turn it off for wardriving.
- Drones that send Remote ID only over Wi-Fi are not seen.
- Flock hits the Biscuit classifies itself go into the log at the confidence its method deserves.
- With the screen off, Android stops the phone's own scan. The Biscuit's feed continues.

**Wi-Fi channels** (top bar menu, or MODE > RADIO TOOLS) shows how crowded each channel is, from the networks the Biscuit
reports. Nothing else pauses for it. It is not a true spectrum view: the Biscuit does not send raw radio data.

SCAN on the main screen listens to Bluetooth first and then Wi-Fi. Alerts wait until it is done.

The app has no internet permission, so it cannot upload anything; the build fails if it ever gains one.

The top bar menu also switches the app art (original SquachWatch or new) and shows or hides the settings that do nothing on a
phone. They are hidden at first.

Wardriving uses the phone's location and writes WiGLE files. **Save logs to Downloads** copies them out.

Left out: squads and messages (this app never transmits as SquachWatch), LoRa, human sensing and firmware updates. Their
settings are hidden unless you ask for them.

## How it works

    Biscuit --BLE text--> native/core/biscuit.cpp --> 802.11 frames and adverts --+
    phone BLE scan ---------------------------------> adverts --------------------+--> firmware/ --> screen
    phone location ---------------------------------> NMEA -----------------------+

`firmware/` is a submodule of SquachWatch-CYD at a fixed commit, built with that project's own emulator and Linux
shims. It is not edited; `native/CMakeLists.txt` changes a few lines in build-time copies of its two settings files. The
original app icon is that project's `cardputer-zero/assets/squachwatch.png`.

## Build

    git clone --recurse-submodules --shallow-submodules https://github.com/MethOS-32bit/Squackwatch-biscuit-
    ./gradlew assembleRelease                                    # the APK (Android Studio works too)
    cmake -S native -B host && cmake --build host -j && ctest --test-dir host    # the tests, no phone needed

`app/sideload.keystore` is public on purpose, so that builds install over each other. Its signature does not prove who made an
APK. Use a private key before giving the app to other people.

## Licence

GPL-3.0, as SquachWatch-CYD is. A detection is a guess from radio signatures, not proof.
