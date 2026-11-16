#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Build the pad2-spatial KernelSU module.
#   ./build.sh ODM_IMG [ADB_SERIAL]
# ODM_IMG: odm.img (EROFS) from the stock OxygenOS full OTA that matches your tablet's vendor build
#          (extract it from payload.bin, e.g. with payload-dumper-go -p odm payload.bin).
# The Dolby decoder binary is read from your own tablet over adb (root via su).
# Needs: clang + lld with the aarch64 Android target, llvm-readelf, dump.erofs (erofs-utils), adb, zip.
set -eu
ODM=${1:?usage: ./build.sh ODM_IMG [ADB_SERIAL]}
ADB="adb${2:+ -s $2}"
CC="clang --target=aarch64-linux-android34 -fuse-ld=lld"
B=build; M=$B/module; F=$M/files
rm -rf "$B"; mkdir -p "$B/obj" "$F/odm_lib64/soundfx" "$F/odm_etc/spatializer" "$F/odm_bin/hw"

# 1. our code
$CC -O2 -fPIC -shared -nostdlib -Wl,-soname,libdl.so -o "$B/obj/libdl.so" src/stub_libdl.c
$CC -O2 -fPIC -shared -nostdlib -Wl,--hash-style=both -Wl,-soname,libspatforce.so \
    -o "$F/odm_lib64/libspatforce.so" src/spatforce.c
$CC -O2 -fPIC -shared -nostdlib -Wl,--hash-style=both -Wl,-soname,libOplusSpatializer.so \
    -L"$B/obj" -ldl -o "$F/odm_lib64/soundfx/libOplusSpatializer.so" src/spatshim.c
$CC -O2 -static -nostdlib -ffreestanding -fno-stack-protector -Wl,-e,_start \
    -o "$F/launcher" src/launcher.c

# 2. OnePlus spatializer from the stock odm image (the ROM's audio_effects.xml already names libOplusSpatializer.so)
cat_odm() { dump.erofs --cat --path="$1" "$ODM" > "$2"; [ -s "$2" ] || { echo "missing $1 in $ODM" >&2; exit 1; }; }
cat_odm /lib64/soundfx/liboplus_spatializer.so "$F/odm_lib64/soundfx/liboplus_spatializer.so"
cat_odm /lib64/liboplus_spat_audiox.so          "$F/odm_lib64/liboplus_spat_audiox.so"
cat_odm /lib64/libstdc++.so                     "$F/odm_lib64/libstdc++.so"
for f in $(dump.erofs --ls --path=/etc/spatializer "$ODM" | awk '/\.bin$/ {print $NF}'); do
    cat_odm "/etc/spatializer/$f" "$F/odm_etc/spatializer/$f"
done

# 3. the untouched Dolby C2 service binary from the tablet (if this module is already active,
#    /vendor/bin/hw/... is our launcher, so read the saved copy instead)
DOLBY=/vendor/bin/hw/vendor.dolby.media.c2@1.0-service
$ADB shell su -c "'if [ -f /odm/bin/hw/${DOLBY##*/}.real ]; then cat /odm/bin/hw/${DOLBY##*/}.real; else cat $DOLBY; fi'" \
    > "$F/odm_bin/hw/${DOLBY##*/}.real"
[ "$(wc -c < "$F/odm_bin/hw/${DOLBY##*/}.real")" -gt 16384 ] || { echo "could not read the Dolby service binary" >&2; exit 1; }

cp module/module.prop module/post-fs-data.sh module/sepolicy.rule module/system.prop "$M/"
(cd "$M" && zip -qr ../pad2-spatial.zip .)
echo "built $B/pad2-spatial.zip"
ls "$F/odm_etc/spatializer" | wc -l | xargs echo "tuning files:"
