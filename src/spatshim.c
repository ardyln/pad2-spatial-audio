/* SPDX-License-Identifier: GPL-3.0-or-later */
/* libOplusSpatializer.so - wrapper around OnePlus's liboplus_spatializer.so (OnePlus Pad 2).
 * Forwards everything to the real effect and, after SET_CONFIG / ENABLE, sends the OnePlus
 * parameter 0x100100ba (max channel count) that OnePlus's own audio service would send.
 * Without it the algorithm runs with mMaxChannelCount=0 and outputs silence. */
#include <stdint.h>
#include <stddef.h>
#define RTLD_NOW 2
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
#define REAL_LIB "/odm/lib64/soundfx/liboplus_spatializer.so"
#define OPLUS_PARAM_MAX_CH 0x100100ba
typedef struct effect_interface_s {
    int32_t (*process)(void *self, void *in, void *out);
    int32_t (*command)(void *self, uint32_t cmd, uint32_t size, void *data, uint32_t *rsize, void *rdata);
    int32_t (*get_descriptor)(void *self, void *desc);
    int32_t (*process_reverse)(void *self, void *in, void *out);
} itf_t;
typedef struct {
    uint32_t tag, version;
    const char *name, *implementor;
    int32_t (*create_effect)(const void *uuid, int32_t session, int32_t io, void **handle);
    int32_t (*release_effect)(void *handle);
    int32_t (*get_descriptor)(const void *uuid, void *desc);
} lib_t;
typedef struct { const itf_t *itf; const itf_t **real; int32_t sent; } wrap_t;   /* handle = &wrap.itf */

__attribute__((visibility("default"))) lib_t AELI;
static lib_t *real_lib;
static wrap_t slots[16];

static void send_max_ch_raw(const itf_t **real, int32_t n) {
    struct { int32_t status; uint32_t psize, vsize; int32_t id; int32_t val; } p = {0, 4, 4, OPLUS_PARAM_MAX_CH, n};
    int32_t reply = 0; uint32_t rsize = sizeof(reply);
    (*real)->command((void *)real, 5 /* EFFECT_CMD_SET_PARAM */, sizeof(p), &p, &rsize, &reply);
}
/* Send only on change: the effect commits a channel change when new != last; re-sending the
   same value copies new into last and cancels the pending commit. */
#define send_max_ch(W, N) do { if ((W)->sent != (N)) { (W)->sent = (N); send_max_ch_raw((W)->real, (N)); } } while (0)
static int32_t popcount(uint32_t v) { int32_t c = 0; while (v) { c += v & 1; v >>= 1; } return c; }

static int32_t w_process(void *self, void *in, void *out) {
    const itf_t **r = ((wrap_t *)self)->real; return r ? (*r)->process((void *)r, in, out) : -22;
}
static int32_t w_reverse(void *self, void *in, void *out) {
    const itf_t **r = ((wrap_t *)self)->real; return (r && (*r)->process_reverse) ? (*r)->process_reverse((void *)r, in, out) : -38;
}
static int32_t w_desc(void *self, void *d) {
    const itf_t **r = ((wrap_t *)self)->real; return r ? (*r)->get_descriptor((void *)r, d) : -22;
}
static int32_t w_command(void *self, uint32_t cmd, uint32_t size, void *data, uint32_t *rsize, void *rdata) {
    wrap_t *w = (wrap_t *)self;
    if (!w->real) return -22;
    if (cmd == 1 /* SET_CONFIG */ && data && size >= 24) {   /* before: buffers get sized from it */
        int32_t n0 = popcount(*(const uint32_t *)((const char *)data + 20));
        send_max_ch(w, n0 > 2 ? n0 : 12);
    }
    int32_t ret = (*w->real)->command((void *)w->real, cmd, size, data, rsize, rdata);
    if (cmd == 1 /* SET_CONFIG */ && data && size >= 24) {
        uint32_t ch_mask = *(const uint32_t *)((const char *)data + 20);   /* inputCfg.channels */
        int32_t n = popcount(ch_mask);
        send_max_ch(w, n > 2 ? n : 12);
    } else if (cmd == 3 /* ENABLE */) {
        if (w->sent == 0) send_max_ch(w, 12);
    }
    return ret;
}
static const itf_t wrap_itf = { w_process, w_command, w_desc, w_reverse };

static int32_t w_create(const void *uuid, int32_t session, int32_t io, void **handle) {
    void *rh = NULL;
    int32_t ret = real_lib->create_effect(uuid, session, io, &rh);
    if (ret != 0 || !rh) return ret;
    for (int i = 0; i < 16; i++) if (!slots[i].real) {
        slots[i].itf = &wrap_itf; slots[i].real = (const itf_t **)rh; slots[i].sent = 0;
        *handle = &slots[i]; return 0;
    }
    *handle = rh; return 0;                      /* out of slots: hand back the real effect */
}
static int32_t w_release(void *handle) {
    for (int i = 0; i < 16; i++) if ((void *)&slots[i] == handle) {
        void *rh = (void *)slots[i].real;
        int32_t ret = real_lib->release_effect(rh);   /* release first, then forget it */
        slots[i].real = NULL; slots[i].sent = 0;
        return ret;
    }
    return real_lib->release_effect(handle);
}
__attribute__((constructor)) static void init(void) {
    void *h = dlopen(REAL_LIB, RTLD_NOW);
    if (!h) return;
    real_lib = (lib_t *)dlsym(h, "AELI");
    if (!real_lib) return;
    AELI = *real_lib;
    AELI.create_effect = w_create;
    AELI.release_effect = w_release;
}
