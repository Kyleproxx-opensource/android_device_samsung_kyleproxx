/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Runs a sensors HAL on the device, with the framework stopped, and prints
 * rate and mean reading of every sensor.
 */
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <hardware/sensors.h>

struct Stat { int n; double sum[3]; float lo[3], hi[3]; int status; int64_t first, last; int flushed; };
static Stat stats[64];
static sensors_poll_device_1_t *dev;
static const sensor_t *list;
static int count;

static void *loop(void *) {
    sensors_event_t e[16];
    for (;;) {
        int n = dev->poll(&dev->v0, e, 16);
        if (n <= 0) { printf("poll %d\n", n); return 0; }
        for (int i = 0; i < n; i++)
            for (int s = 0; s < count; s++) {
                if (e[i].type == SENSOR_TYPE_META_DATA) { if (e[i].meta_data.sensor == list[s].handle) stats[s].flushed++; continue; }
                if (e[i].sensor != list[s].handle) continue;
                Stat &t = stats[s];
                for (int k = 0; k < 3; k++) {
                    t.sum[k] += e[i].data[k];
                    if (!t.n || e[i].data[k] < t.lo[k]) t.lo[k] = e[i].data[k];
                    if (!t.n || e[i].data[k] > t.hi[k]) t.hi[k] = e[i].data[k];
                }
                if (!t.n) t.first = e[i].timestamp;
                t.last = e[i].timestamp; t.status = e[i].acceleration.status; t.n++;
            }
    }
}

int main(int argc, char **argv) {
    void *l = argc > 1 ? dlopen(argv[1], RTLD_NOW) : 0;
    if (!l) { printf("%s\n", dlerror()); return 1; }
    sensors_module_t *m = (sensors_module_t *)dlsym(l, HAL_MODULE_INFO_SYM_AS_STR);
    int r = m->common.methods->open(&m->common, SENSORS_HARDWARE_POLL, (hw_device_t **)&dev);
    if (r) { printf("open %d\n", r); return 1; }
    count = m->get_sensors_list(m, &list);      /* the vendor one fills it in on open */
    const bool v1 = dev->common.version >= SENSORS_DEVICE_API_VERSION_1_3;
    pthread_t t; pthread_create(&t, 0, loop, 0);
    const int secs = argc > 2 ? atoi(argv[2]) : 5;
    for (int s = 0; s < count; s++) {
        r = v1 ? dev->batch(dev, list[s].handle, 0, 50000000, 0) : 0;
        int r2 = dev->activate(&dev->v0, list[s].handle, 1);
        int r3 = v1 ? dev->flush(dev, list[s].handle) : dev->setDelay(&dev->v0, list[s].handle, 50000000);
        printf("%s: %d %d %d\n", list[s].name, r, r2, r3);
    }
    sleep(secs);
    timespec b, c; clock_gettime(CLOCK_BOOTTIME, &b); clock_gettime(CLOCK_REALTIME, &c);
    for (int s = 0; s < count; s++) {
        dev->activate(&dev->v0, list[s].handle, 0);
        Stat &t = stats[s]; int n = t.n ? t.n : 1;
        printf("%-34s n=%d %.1fHz mean %.2f %.2f %.2f  min %.2f %.2f %.2f max %.2f %.2f %.2f status %d flushed %d clock %s\n",
                list[s].name, t.n, t.n > 1 ? (t.n - 1) * 1e9 / (t.last - t.first) : 0,
                t.sum[0] / n, t.sum[1] / n, t.sum[2] / n, t.lo[0], t.lo[1], t.lo[2], t.hi[0], t.hi[1], t.hi[2], t.status, t.flushed,
                !t.n ? "-" : llabs(t.last / 1000000000 - b.tv_sec) < 60 ? "boottime" : llabs(t.last / 1000000000 - c.tv_sec) < 60 ? "WALL" : "?");
    }
    fflush(stdout); _exit(0);
}
