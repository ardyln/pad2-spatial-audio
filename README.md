# pad2-spatial-audio

A KernelSU module that makes **Android's spatializer (spatial audio) work on the OnePlus Pad 2
(OPD2403) under AOSP-based ROMs**. It was developed and tested on an AOSPA-based ROM, with the stock
OxygenOS 16 vendor/odm partitions underneath.

With it, Dolby Atmos music (tested with Apple Music) reaches Android's spatializer as
multichannel. OnePlus's own spatializer then renders it binaurally to Bluetooth headphones.

Without it, the tablet behaves like this:
- "Spatial audio" in the headphones' Bluetooth settings is missing or does nothing;
- the logs show `Spatializer: init(): No Spatializer found`;
- Atmos plays as plain stereo.

## Why it's broken: four separate gaps

Each one alone is enough to block spatial audio, and they were found in this order:

| # | Gap | Symptom | Fix in this module |
|---|---|---|---|
| 1 | **The spatializer library is missing.** The ROM's `audio_effects.xml` declares a `spatializer` effect in `libOplusSpatializer.so`, but no such file exists on the device. The real effect is OnePlus's `liboplus_spatializer.so` (+ `liboplus_spat_audiox.so`, its `libstdc++.so` and 20 tuning files), which only ships in stock OxygenOS's odm. | `No Spatializer found` | The stock files are added to `/odm/lib64` and `/odm/etc/spatializer` via a tmpfs overlay. |
| 2 | **The Dolby decoder never outputs multichannel to headphones.** In the Dolby C2 decoder, `dolby::DdpDynamicConfig::getOutChannelCount()` returns the decoded channel count only when the output device is HDMI (`0x400`), and 2 otherwise. Apple Music's Atmos stream is therefore always stereo by the time Android sees it, so nothing gets spatialized. | Atmos plays as `chmask 0x3` on the normal mixer | `libspatforce.so` replaces that one function (clamps to 6…8 channels). A tiny static launcher, bind-mounted over the service binary, execs the **unmodified** Dolby service with it in `LD_PRELOAD`. |
| 3 | **OnePlus's effect waits for a parameter Android never sends.** OnePlus's framework sends vendor parameter `0x100100ba` (max channel count) to the effect. AOSP doesn't, so the effect logs `channel 12, mMaxChannelCount 0` and outputs silence. | Silence with Spatial audio on | `libOplusSpatializer.so` (the name the ROM's config already expects) is our wrapper. It loads the real effect and sends `0x100100ba` once per configuration. It sends only on change, because re-sending the same value cancels the effect's pending commit. |
| 4 | **The spatial output can't reach Bluetooth.** The spatializer output lives in Qualcomm's primary audio HAL module, which talks to Bluetooth only through **A2DP offload**. The ROM disables offload: normal Bluetooth audio uses the software `bluetooth_qti` module instead. | Silence; the driver logs `StreamPCM open: BT device 8 not connected or not ready` and `write error -22 usecase(spatial-audio-playback)` | A2DP offload is turned on with the exact properties from stock OxygenOS's `vendor/build.prop` (`module/system.prop`), applied with `resetprop` in `post-fs-data`. |

### Verified result

Tested with Apple Music and REDMI Buds 8 Pro, Spatial audio on:

- **Atmos reaches the spatializer:** Apple Music Atmos plays as 5.1 (`chmask 0x3F`) on a
  `SPATIALIZER` output thread to `AUDIO_DEVICE_OUT_BLUETOOTH_A2DP`.
- **The effect renders real audio:** it gets a 12-channel configuration and produces non-zero
  output, peaking around 0.6 on a loud track.
- **The audio driver accepts the stream** (no `BT device not connected` errors), and the
  user hears the spatialized mix.
- **Spatial audio toggles cleanly.** Toggling Spatial audio off and on in Bluetooth settings closes and
  reopens the spatial output (≈2 s gap), with no crashes.

**Not yet verified:**
- Phone and video calls over Bluetooth with A2DP offload on.
- Codecs other than the one the Buds negotiated.
- Head tracking (Android reports no head tracker).

## Build

You need:
- a Linux PC with `clang` + `lld` (an `aarch64-linux-android` target, no NDK needed), `dump.erofs`
  (erofs-utils), `adb` and `zip`;
- the tablet rooted with KernelSU (or Magisk) and connected over adb;
- **`odm.img` from the stock OxygenOS full OTA that matches your tablet's vendor build.** The
  spatializer files come from there. Get the full OTA zip, e.g. with Oxygen Updater, and extract
  `odm.img` from its `payload.bin` (e.g. `payload-dumper-go -p odm payload.bin`).

```sh
./build.sh path/to/odm.img             # or: ./build.sh path/to/odm.img <adb-serial>
```

`build.sh` does three things:
1. compiles the three small C programs in `src/`;
2. extracts OnePlus's files from your `odm.img`;
3. reads the original Dolby decoder service from your own tablet.

It writes `build/pad2-spatial.zip`. Install that with the KernelSU app (or
`/data/adb/ksud module install`) and reboot. Then turn on **Settings → Connected devices →
(your headphones) → Spatial audio**.

This repo contains **no OnePlus or Dolby files**. They come from your own device and firmware
at build time.

### Check it worked

While Atmos music plays:

```sh
adb shell dumpsys media.audio_policy | grep -A1 '^ Spatializer:'   # mLevel: MULTICHANNEL
adb shell dumpsys media.audio_flinger | grep -A12 'SPATIALIZER' | grep -E 'devices|Frames written'
adb logcat -d | grep -E 'BT device 8 not connected|Fatal signal'    # should print nothing
```

`adb shell getprop` can't read the offload properties (access denied). Use
`adb shell su -c getprop ro.bluetooth.a2dp_offload.supported`.

## Undo

- **Everything:** disable or remove the module and reboot. Nothing on `/vendor` or `/odm` is
  modified. Everything lives in a tmpfs (`/mnt/pad2spat`) and in mounts that vanish on reboot.
- **Only A2DP offload,** e.g. if Bluetooth calls misbehave: delete `system.prop` from
  `/data/adb/modules/pad2-spatial/` and reboot. Spatial audio then goes silent again; turn it
  off in the Bluetooth settings.

## How it fits together

```
Apple Music ──EAC3-JOC──▶ Dolby C2 decoder (unmodified, + libspatforce: 5.1 instead of stereo)
            ──5.1──▶ AudioFlinger SPATIALIZER thread
            ──▶ libOplusSpatializer.so (wrapper: sends 0x100100ba) ─▶ liboplus_spatializer.so (stock)
            ──binaural stereo──▶ primary HAL ─▶ A2DP offload (stock props) ─▶ headphones
```

At boot, `post-fs-data.sh` does the following:
1. applies `system.prop` with `resetprop` (KernelSU without a metamodule
   doesn't);
2. builds a tmpfs;
3. overlays `/odm/lib64`, `/odm/etc` and `/odm/bin`;
4. bind-mounts the launcher over `/vendor/bin/hw/vendor.dolby.media.c2@1.0-service`.

`sepolicy.rule` lets the `mediacodec` domain exec the saved original service binary from the
launcher.

## Notes and limits

- **After restarting the audio HAL by hand** (`setprop ctl.restart vendor.audio-hal`), turn
  Bluetooth off and on (or reconnect the headphones). With A2DP offload, the Bluetooth stack
  keeps its own session with the HAL, and a HAL restart drops it. Spatial audio stays
  silent with `BT device 8 not connected` until the headphones reconnect. A normal reboot
  doesn't have this problem.
- **Built against one vendor build.** The `getOutChannelCount` override relies on the field
  offset (`this+0x10`) in that build's `libcodec2_soft_ddpdec.so`, and the wrapper on OnePlus's
  parameter ID. If a vendor (OxygenOS firmware) update changes either, rebuild against the new
  `odm.img` and check the logs before trusting it.
- **Forcing 5.1/7.1 also applies to wired and speaker output** while the module is active. The
  spatializer or Android's downmix handles that; no problems were seen, but it's less tested.
- **The proper fix is in the ROM:** ship the OnePlus spatializer under the name its config
  uses, send its channel-count parameter, and enable A2DP offload as stock does.

## Sister project

For the POCO F7 Pro (same SoC; there the only gap was a missing spatializer output in the audio
policy), see [zorn-spatial-output](https://github.com/ardyln/zorn-spatial-output).

## License

GPL-3.0-or-later. See [LICENSE](LICENSE).
