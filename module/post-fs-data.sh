#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# pad2-spatial: set up at post-fs-data, before class hal starts. Everything lives in a tmpfs.
MODDIR=${0%/*}
F=$MODDIR/files
T=/mnt/pad2spat
[ -f "$MODDIR/disable" ] && exit 0
# Apply system.prop ourselves (KSU 3 without a metamodule doesn't), before Bluetooth starts.
RP=/data/adb/ksu/bin/resetprop
if [ -x "$RP" ] && [ -f "$MODDIR/system.prop" ]; then
  grep -E '^[a-z][^=]*=' "$MODDIR/system.prop" | while IFS='=' read -r k v; do "$RP" "$k" "$v"; done
fi
mkdir -p $T
mount -t tmpfs -o mode=0755,size=32m tmpfs $T || exit 0
cp -r $F/odm_lib64 $F/odm_etc $F/odm_bin $T/
cp $F/launcher $T/launcher
chmod -R a+rX $T
chmod 0755 $T/launcher $T/odm_bin/hw/vendor.dolby.media.c2@1.0-service.real
chcon -R u:object_r:vendor_file:s0 $T/odm_lib64 $T/odm_bin
chcon -R u:object_r:vendor_configs_file:s0 $T/odm_etc
chcon u:object_r:mediacodec_exec:s0 $T/launcher $T/odm_bin/hw/vendor.dolby.media.c2@1.0-service.real
mount -t overlay overlay -o lowerdir=$T/odm_lib64:/odm/lib64 /odm/lib64
mount -t overlay overlay -o lowerdir=$T/odm_etc:/odm/etc /odm/etc
mount -t overlay overlay -o lowerdir=$T/odm_bin:/odm/bin /odm/bin
mount --bind $T/launcher /vendor/bin/hw/vendor.dolby.media.c2@1.0-service
echo "pad2-spatial: overlays + launcher in place" > /dev/kmsg
