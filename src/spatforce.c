/* SPDX-License-Identifier: GPL-3.0-or-later */
/* libspatforce.so - preloaded into the Dolby C2 decoder service (vendor.dolby.media.c2@1.0-service).
 * dolby::DdpDynamicConfig::getOutChannelCount() returns the decoded channel count only for HDMI
 * (device 0x400) and 2 for everything else, so Atmos reaches Android's spatializer as stereo.
 * The function is called through the vtable via a symbol relocation, so defining it here wins.
 * Return the decoded count ([this+0x10]), clamped to 6..8 (5.1 / 7.1). */
#include <stdint.h>
__attribute__((visibility("default")))
uint32_t _ZN5dolby16DdpDynamicConfig18getOutChannelCountEv(void *self) {
    uint32_t n = *(const uint32_t *)((const char *)self + 0x10);
    if (n < 6) n = 6;
    if (n > 8) n = 8;
    return n;
}
