/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Open source sensors HAL for the kyleproxx: BMC150 accelerometer (bma2x2) and
 * magnetometer (bmm050), GP2A proximity sensor. Everything is read from the
 * kernel's input devices, no daemon is needed.
 */
#define LOG_TAG "hawaii.sensors"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include <cutils/log.h>
#include <hardware/sensors.h>

#include "Compass.h"

#define MAG_CALIBRATION "/data/misc/sensor/mag_offset"

/* bma2x2: 14 bit left aligned, +-2 g */
static const float ACCEL_SCALE = GRAVITY_EARTH / 16384;
/* bmm050: 1/16 uT */
static const float MAG_SCALE = 1.0f / 16;
/* the driver reports 0 (near) or 1 */
static const float PROXIMITY_CM = 5.0f;

enum { ACCEL, MAG, PROXIMITY, NUM_DEVICES };        /* input devices */
enum { S_ACCEL, S_MAG, S_ORIENTATION, S_PROXIMITY, NUM_SENSORS };
/* sensor handles are index + 1 */

static const struct sensor_t kSensors[NUM_SENSORS] = {
    { .name = "BMC150 Accelerometer", .vendor = "Bosch Sensortec", .version = 1,
      .handle = S_ACCEL + 1, .type = SENSOR_TYPE_ACCELEROMETER,
      .maxRange = 2 * GRAVITY_EARTH, .resolution = GRAVITY_EARTH / 4096, .power = 0.13f,
      .minDelay = 10000, .fifoReservedEventCount = 0, .fifoMaxEventCount = 0,
      .stringType = SENSOR_STRING_TYPE_ACCELEROMETER, .requiredPermission = "",
      .maxDelay = 200000, .flags = SENSOR_FLAG_CONTINUOUS_MODE, .reserved = {} },
    { .name = "BMC150 Magnetometer", .vendor = "Bosch Sensortec", .version = 1,
      .handle = S_MAG + 1, .type = SENSOR_TYPE_MAGNETIC_FIELD,
      .maxRange = 1600.0f, .resolution = 0.3f, .power = 0.5f,
      .minDelay = 33333, .fifoReservedEventCount = 0, .fifoMaxEventCount = 0,
      .stringType = SENSOR_STRING_TYPE_MAGNETIC_FIELD, .requiredPermission = "",
      .maxDelay = 200000, .flags = SENSOR_FLAG_CONTINUOUS_MODE, .reserved = {} },
    { .name = "BMC150 Orientation", .vendor = "The LineageOS Project", .version = 1,
      .handle = S_ORIENTATION + 1, .type = SENSOR_TYPE_ORIENTATION,
      .maxRange = 360.0f, .resolution = 1.0f, .power = 0.63f,
      .minDelay = 20000, .fifoReservedEventCount = 0, .fifoMaxEventCount = 0,
      .stringType = SENSOR_STRING_TYPE_ORIENTATION, .requiredPermission = "",
      .maxDelay = 200000, .flags = SENSOR_FLAG_CONTINUOUS_MODE, .reserved = {} },
    { .name = "GP2A Proximity", .vendor = "SHARP", .version = 1,
      .handle = S_PROXIMITY + 1, .type = SENSOR_TYPE_PROXIMITY,
      .maxRange = PROXIMITY_CM, .resolution = PROXIMITY_CM, .power = 0.75f,
      .minDelay = 0, .fifoReservedEventCount = 0, .fifoMaxEventCount = 0,
      .stringType = SENSOR_STRING_TYPE_PROXIMITY, .requiredPermission = "",
      .maxDelay = 0, .flags = SENSOR_FLAG_ON_CHANGE_MODE | SENSOR_FLAG_WAKE_UP, .reserved = {} },
};

static const char *const kDeviceNames[NUM_DEVICES] = { "bma2x2", "bmm050", "proximity_sensor" };

struct InputDevice {
    int fd;
    char sysfs[64];
    bool enabled;
    int delayMs;
    int value[3];
};

struct sensors_context_t {
    sensors_poll_device_1_t device;
    pthread_mutex_t lock;
    int wake[2];
    InputDevice input[NUM_DEVICES];
    bool active[NUM_SENSORS];
    int delayMs[NUM_SENSORS];
    int flushes[NUM_SENSORS];
    bool reportProximity;       /* on-change sensors report once when enabled */

    MagCalibration calibration;
    bool haveAcc, haveMag;
    Vec3 acc, mag;              /* smoothed, for the orientation */
};

static int64_t now() {
    struct timespec t;
    clock_gettime(CLOCK_BOOTTIME, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

/* ---- input devices ---- */

static int writeInt(const InputDevice &dev, const char *node, int value) {
    char path[96], text[16];
    snprintf(path, sizeof(path), "%s/%s", dev.sysfs, node);
    const int fd = open(path, O_WRONLY | O_CLOEXEC);
    const int len = snprintf(text, sizeof(text), "%d", value);
    int err = 0;
    if (fd < 0 || write(fd, text, len) != len) {
        err = -errno;
        ALOGE("can't write %d to %s: %s", value, path, strerror(errno));
    }
    if (fd >= 0)
        close(fd);
    return err;
}

static void openInputs(sensors_context_t *ctx) {
    for (int i = 0; i < NUM_DEVICES; i++)
        ctx->input[i].fd = -1;
    DIR *dir = opendir("/dev/input");
    if (!dir)
        return;
    while (struct dirent *e = readdir(dir)) {
        char path[32], name[80] = "";
        if (strncmp(e->d_name, "event", 5) || strlen(e->d_name) > 10)
            continue;
        snprintf(path, sizeof(path), "/dev/input/%s", e->d_name);
        const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;
        ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
        int i = 0;
        while (i < NUM_DEVICES && strcmp(name, kDeviceNames[i]))
            i++;
        if (i == NUM_DEVICES || ctx->input[i].fd >= 0) {
            close(fd);
            continue;
        }
        ctx->input[i].fd = fd;
        snprintf(ctx->input[i].sysfs, sizeof(ctx->input[i].sysfs), "/sys/class/input/%s/device",
                e->d_name);
    }
    closedir(dir);
    for (int i = 0; i < NUM_DEVICES; i++) {
        if (ctx->input[i].fd < 0)
            ALOGE("no input device %s", kDeviceNames[i]);
        else
            writeInt(ctx->input[i], "enable", 0);
    }
}

/* BMA2X2_BW_*, about half the sampling rate */
static int accelBandwidth(int delayMs) {
    return delayMs >= 60 ? 0x08 : delayMs >= 30 ? 0x09 : delayMs >= 15 ? 0x0A : 0x0B;
}

/* Brings one input device in line with the sensors using it. Call locked. */
static int updateDevice(sensors_context_t *ctx, int which) {
    InputDevice &dev = ctx->input[which];
    int delay = 200;
    bool enable = false;
    for (int s = 0; s < NUM_SENSORS; s++) {
        const bool uses = which == ACCEL ? (s == S_ACCEL || s == S_ORIENTATION)
                : which == MAG ? (s == S_MAG || s == S_ORIENTATION) : s == S_PROXIMITY;
        if (uses && ctx->active[s]) {
            enable = true;
            if (ctx->delayMs[s] < delay)
                delay = ctx->delayMs[s];
        }
    }
    if (which == MAG && delay < 33)
        delay = 33;             /* 30 Hz is all it can do */
    if (dev.fd < 0)
        return enable ? -ENODEV : 0;

    int err = 0;
    if (enable && which == MAG && !dev.enabled) {
        writeInt(dev, "op_mode", 0 /* normal */);
        writeInt(dev, "odr", 30);
    }
    if (enable && which != PROXIMITY && dev.delayMs != delay) {
        if (which == ACCEL)
            writeInt(dev, "bandwidth", accelBandwidth(delay));
        err = writeInt(dev, "delay", delay);
        if (!err)
            dev.delayMs = delay;
    }
    if (enable != dev.enabled) {
        err = writeInt(dev, "enable", enable);
        if (!err)
            dev.enabled = enable;
        if (which == MAG && !enable)
            writeInt(dev, "op_mode", 2 /* suspend */);
    }
    return err;
}

static int updateDevices(sensors_context_t *ctx, int sensor) {
    if (sensor == S_PROXIMITY)
        return updateDevice(ctx, PROXIMITY);
    int err = 0;
    if (sensor != S_MAG)
        err = updateDevice(ctx, ACCEL);
    if (sensor != S_ACCEL && !err)
        err = updateDevice(ctx, MAG);
    return err;
}

/* ---- events ---- */

static void initEvent(sensors_event_t *e, int sensor, int64_t time) {
    memset(e, 0, sizeof(*e));
    e->version = sizeof(*e);
    e->sensor = kSensors[sensor].handle;
    e->type = kSensors[sensor].type;
    e->timestamp = time;
}

static void smooth(Vec3 *v, const Vec3 &sample, bool *have) {
    const float k = *have ? 0.25f : 1.0f;
    *v = *v - (*v - sample) * k;
    *have = true;
}

/* Handles one complete reading, produces up to two events. */
static int processSample(sensors_context_t *ctx, int which, sensors_event_t *out) {
    const int64_t time = now();
    const int *raw = ctx->input[which].value;
    int n = 0;
    if (which == ACCEL) {
        const Vec3 v = Vec3{ float(raw[0]), float(raw[1]), float(raw[2]) } * ACCEL_SCALE;
        if (ctx->active[S_ACCEL]) {
            initEvent(&out[n], S_ACCEL, time);
            out[n].acceleration.x = v.x;
            out[n].acceleration.y = v.y;
            out[n].acceleration.z = v.z;
            out[n++].acceleration.status = SENSOR_STATUS_ACCURACY_HIGH;
        }
        smooth(&ctx->acc, v, &ctx->haveAcc);
        Vec3 o;
        if (ctx->active[S_ORIENTATION] && ctx->haveMag
                && computeOrientation(ctx->acc, ctx->calibration.apply(ctx->mag), &o)) {
            initEvent(&out[n], S_ORIENTATION, time);
            out[n].orientation.azimuth = o.x;
            out[n].orientation.pitch = o.y;
            out[n].orientation.roll = o.z;
            out[n++].orientation.status = ctx->calibration.accuracy();
        }
    } else if (which == MAG) {
        const Vec3 v = Vec3{ float(raw[0]), float(raw[1]), float(raw[2]) } * MAG_SCALE;
        if (v.length() == 0)
            return 0;           /* nothing measured yet */
        const MagCalibration::Accuracy before = ctx->calibration.accuracy();
        if (ctx->calibration.add(v) && ctx->calibration.accuracy() > before)
            ctx->calibration.save(MAG_CALIBRATION);
        smooth(&ctx->mag, v, &ctx->haveMag);
        if (ctx->active[S_MAG]) {
            const Vec3 c = ctx->calibration.apply(v);
            initEvent(&out[n], S_MAG, time);
            out[n].magnetic.x = c.x;
            out[n].magnetic.y = c.y;
            out[n].magnetic.z = c.z;
            out[n++].magnetic.status = ctx->calibration.accuracy();
        }
    } else if (ctx->active[S_PROXIMITY]) {
        initEvent(&out[n], S_PROXIMITY, time);
        out[n++].distance = raw[0] * PROXIMITY_CM;
    }
    return n;
}

static int readDevice(sensors_context_t *ctx, int which, sensors_event_t *data, int count) {
    InputDevice &dev = ctx->input[which];
    int n = 0;
    struct input_event e;
    /* a sample may produce two events; what doesn't fit stays in the kernel */
    while (n + 2 <= count && read(dev.fd, &e, sizeof(e)) == (ssize_t)sizeof(e)) {
        if (e.type == EV_ABS) {
            if (which == PROXIMITY) {
                if (e.code == ABS_DISTANCE)
                    dev.value[0] = e.value;
            } else if (e.code <= ABS_Z) {
                dev.value[e.code] = e.value;
            }
        } else if (e.type == EV_SYN && e.code == SYN_REPORT) {
            n += processSample(ctx, which, data + n);
        }
    }
    return n;
}

static int collect(sensors_context_t *ctx, sensors_event_t *data, int count) {
    int n = 0;
    pthread_mutex_lock(&ctx->lock);
    if (ctx->reportProximity && n < count) {
        ctx->reportProximity = false;
        InputDevice &dev = ctx->input[PROXIMITY];
        struct input_absinfo info;
        if (ctx->active[S_PROXIMITY] && ioctl(dev.fd, EVIOCGABS(ABS_DISTANCE), &info) == 0) {
            dev.value[0] = info.value;
            n += processSample(ctx, PROXIMITY, data + n);
        }
    }
    for (int i = 0; i < NUM_DEVICES; i++)
        if (ctx->input[i].fd >= 0)
            n += readDevice(ctx, i, data + n, count - n);
    for (int s = 0; s < NUM_SENSORS; s++) {
        while (ctx->flushes[s] > 0 && n < count) {
            ctx->flushes[s]--;
            sensors_event_t &e = data[n++];
            memset(&e, 0, sizeof(e));
            e.version = META_DATA_VERSION;
            e.type = SENSOR_TYPE_META_DATA;
            e.meta_data.what = META_DATA_FLUSH_COMPLETE;
            e.meta_data.sensor = kSensors[s].handle;
        }
    }
    pthread_mutex_unlock(&ctx->lock);
    return n;
}

static void wake(sensors_context_t *ctx) {
    const char c = 'W';
    if (write(ctx->wake[1], &c, 1) < 0 && errno != EAGAIN)
        ALOGE("can't wake poll: %s", strerror(errno));
}

static int sensors_poll(struct sensors_poll_device_t *dev, sensors_event_t *data, int count) {
    sensors_context_t *ctx = (sensors_context_t *)dev;
    if (count < 2)
        return -EINVAL;
    for (;;) {
        const int n = collect(ctx, data, count);
        if (n)
            return n;
        struct pollfd fds[NUM_DEVICES + 1];
        for (int i = 0; i < NUM_DEVICES; i++)
            fds[i] = { ctx->input[i].fd, POLLIN, 0 };       /* negative ones are ignored */
        fds[NUM_DEVICES] = { ctx->wake[0], POLLIN, 0 };
        if (poll(fds, NUM_DEVICES + 1, -1) < 0 && errno != EINTR)
            return -errno;
        char buf[16];
        while (read(ctx->wake[0], buf, sizeof(buf)) > 0) {}
    }
}

/* ---- control ---- */

static int sensorIndex(int handle) {
    return handle >= 1 && handle <= NUM_SENSORS ? handle - 1 : -1;
}

static int sensors_activate(struct sensors_poll_device_t *dev, int handle, int enabled) {
    sensors_context_t *ctx = (sensors_context_t *)dev;
    const int s = sensorIndex(handle);
    if (s < 0)
        return -EINVAL;
    pthread_mutex_lock(&ctx->lock);
    int err = 0;
    if (ctx->active[s] != (enabled != 0)) {
        ctx->active[s] = enabled != 0;
        err = updateDevices(ctx, s);
        if (err && enabled) {
            ctx->active[s] = false;
            updateDevices(ctx, s);
        }
        if (s == S_PROXIMITY && ctx->active[s])
            ctx->reportProximity = true;
        if (!ctx->input[ACCEL].enabled)
            ctx->haveAcc = false;
        if (!ctx->input[MAG].enabled)
            ctx->haveMag = false;
    }
    pthread_mutex_unlock(&ctx->lock);
    wake(ctx);
    return err;
}

static int sensors_setDelay(struct sensors_poll_device_t *dev, int handle, int64_t ns) {
    sensors_context_t *ctx = (sensors_context_t *)dev;
    const int s = sensorIndex(handle);
    if (s < 0)
        return -EINVAL;
    if (s == S_PROXIMITY)
        return 0;
    int64_t us = ns / 1000;
    if (us < kSensors[s].minDelay)
        us = kSensors[s].minDelay;
    if (us > kSensors[s].maxDelay)
        us = kSensors[s].maxDelay;
    pthread_mutex_lock(&ctx->lock);
    ctx->delayMs[s] = int(us / 1000);
    const int err = updateDevices(ctx, s);
    pthread_mutex_unlock(&ctx->lock);
    return err;
}

static int sensors_batch(struct sensors_poll_device_1 *dev, int handle, int /* flags */,
        int64_t period, int64_t /* latency: there is no fifo */) {
    return sensors_setDelay(&dev->v0, handle, period);
}

static int sensors_flush(struct sensors_poll_device_1 *dev, int handle) {
    sensors_context_t *ctx = (sensors_context_t *)dev;
    const int s = sensorIndex(handle);
    if (s < 0)
        return -EINVAL;
    pthread_mutex_lock(&ctx->lock);
    const bool active = ctx->active[s];
    if (active)
        ctx->flushes[s]++;
    pthread_mutex_unlock(&ctx->lock);
    if (!active)
        return -EINVAL;
    wake(ctx);
    return 0;
}

/* ---- module ---- */

static int sensors_close(struct hw_device_t *dev) {
    sensors_context_t *ctx = (sensors_context_t *)dev;
    if (!ctx)
        return 0;
    for (int i = 0; i < NUM_SENSORS; i++)
        ctx->active[i] = false;
    for (int i = 0; i < NUM_DEVICES; i++) {
        updateDevice(ctx, i);
        if (ctx->input[i].fd >= 0)
            close(ctx->input[i].fd);
    }
    close(ctx->wake[0]);
    close(ctx->wake[1]);
    pthread_mutex_destroy(&ctx->lock);
    delete ctx;
    return 0;
}

static int sensors_open(const hw_module_t *module, const char *name, hw_device_t **device) {
    if (strcmp(name, SENSORS_HARDWARE_POLL))
        return -EINVAL;
    sensors_context_t *ctx = new sensors_context_t();
    if (pipe2(ctx->wake, O_NONBLOCK | O_CLOEXEC) < 0) {
        const int err = -errno;
        delete ctx;
        return err;
    }
    pthread_mutex_init(&ctx->lock, NULL);
    for (int i = 0; i < NUM_SENSORS; i++)
        ctx->delayMs[i] = 200;
    openInputs(ctx);
    if (ctx->calibration.load(MAG_CALIBRATION))
        ALOGI("loaded magnetometer calibration");

    sensors_poll_device_1_t &d = ctx->device;
    d.common.tag = HARDWARE_DEVICE_TAG;
    d.common.version = SENSORS_DEVICE_API_VERSION_1_3;
    d.common.module = const_cast<hw_module_t *>(module);
    d.common.close = sensors_close;
    d.activate = sensors_activate;
    d.setDelay = sensors_setDelay;
    d.poll = sensors_poll;
    d.batch = sensors_batch;
    d.flush = sensors_flush;
    *device = &d.common;
    return 0;
}

static int sensors_get_list(struct sensors_module_t *, struct sensor_t const **list) {
    *list = kSensors;
    return NUM_SENSORS;
}

static struct hw_module_methods_t sensors_methods = {
    .open = sensors_open,
};

struct sensors_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .version_major = 1,
        .version_minor = 0,
        .id = SENSORS_HARDWARE_MODULE_ID,
        .name = "kyleproxx sensors module",
        .author = "The LineageOS Project",
        .methods = &sensors_methods,
    },
    .get_sensors_list = sensors_get_list,
};
