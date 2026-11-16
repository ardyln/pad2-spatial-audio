/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Link-time stand-in for Android's libdl.so (only the symbol names matter; the device's real one is used). */
void *dlopen(const char *f, int m) { return 0; }
void *dlsym(void *h, const char *s) { return 0; }
