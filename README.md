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

Wardriving uses the phone's location and writes WiGLE files. **Save logs to Downloads** copies them out.

Left out: squads and messages (this app never transmits as SquachWatch), LoRa, human sensing and firmware updates. Some of
their screens are still there and do nothing.

## How it works

    Biscuit --BLE text--> native/core/biscuit.cpp --> 802.11 frames and adverts --+
    phone BLE scan ---------------------------------> adverts --------------------+--> firmware/ (unmodified) --> screen
    phone location ---------------------------------> NMEA -----------------------+

`firmware/` is a submodule of SquachWatch-CYD at a fixed commit, built with that project's own emulator and Linux shims.

## Build

    git clone --recurse-submodules --shallow-submodules https://github.com/MethOS-32bit/Squackwatch-biscuit-
    ./gradlew assembleRelease                                    # the APK (Android Studio works too)
    cmake -S native -B host && cmake --build host -j && ctest --test-dir host    # the tests, no phone needed

`app/sideload.keystore` is public on purpose, so that builds install over each other. Its signature does not prove who made an
APK. Use a private key before giving the app to other people.

## Licence

GPL-3.0, as SquachWatch-CYD is. A detection is a guess from radio signatures, not proof.
