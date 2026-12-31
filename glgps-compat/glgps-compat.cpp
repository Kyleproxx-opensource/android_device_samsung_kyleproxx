/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * What glgps, built for Android 4.2, expects from the libraries of Android and doesn't find any
 * more. The linker refuses to start it when a function is missing, also one that is never called.
 *
 * That is so for everything about sensors: glconfig.xml has SensorsEnable="false". These functions
 * are empty here, so nothing depends on how the sensor code of an Android version looks.
 */

#define LOG_TAG "glgps-compat"

#include <log/log.h>
#include <pthread.h>
#include <stddef.h>
#include <stdlib.h>

extern "C" {

// BoringSSL has no such function, or one with other parameters
__attribute__((visibility("default"))) void* CRYPTO_malloc(int size, const char*, int) {
    return malloc(size);
}

// std::__node_alloc of STLport: allocates at least size bytes and tells how many
__attribute__((visibility("default"))) void* _ZNSt12__node_alloc11_M_allocateERj(size_t* size) {
    *size = (*size + 7) & ~7;
    void* memory = malloc(*size);
    if (memory == nullptr) abort();
    return memory;
}

__attribute__((visibility("default"))) void _ZNSt12__node_alloc13_M_deallocateEPvj(void* memory,
                                                                                   size_t) {
    free(memory);
}

// android::Singleton<android::SensorManager>: the instance and its lock
__attribute__((visibility("default"))) void* _ZN7android9SingletonINS_13SensorManagerEE9sInstanceE;
__attribute__((visibility("default"))) pthread_mutex_t
        _ZN7android9SingletonINS_13SensorManagerEE5sLockE = PTHREAD_MUTEX_INITIALIZER;

// Constructors return the object
#define CONSTRUCTOR(name)                                          \
    __attribute__((visibility("default"))) void* name(void* self) { \
        ALOGW("%s: sensors are not supported", __func__);          \
        return self;                                               \
    }
// 0: no sensor, no event, an empty list
#define NOTHING(name)                                      \
    __attribute__((visibility("default"))) void* name() {  \
        ALOGW("%s: sensors are not supported", __func__);  \
        return nullptr;                                    \
    }

CONSTRUCTOR(_ZN7android13SensorManagerC1Ev)
NOTHING(_ZN7android13SensorManager13getSensorListEPPKPKNS_6SensorE)
NOTHING(_ZN7android13SensorManager16getDefaultSensorEi)

// It returns an sp<SensorEventQueue>, which the caller has room for
__attribute__((visibility("default"))) void _ZN7android13SensorManager16createEventQueueEv(
        void** queue, void*) {
    ALOGW("%s: sensors are not supported", __func__);
    *queue = nullptr;
}

NOTHING(_ZN7android16SensorEventQueue4readEP12ASensorEventj)
NOTHING(_ZNK7android16SensorEventQueue12enableSensorEPKNS_6SensorE)
NOTHING(_ZNK7android16SensorEventQueue12setEventRateEPKNS_6SensorEx)
NOTHING(_ZNK7android16SensorEventQueue13disableSensorEPKNS_6SensorE)
NOTHING(_ZNK7android16SensorEventQueue5getFdEv)

NOTHING(_ZNK7android6Sensor11getMaxValueEv)
NOTHING(_ZNK7android6Sensor11getMinDelayEv)
NOTHING(_ZNK7android6Sensor13getPowerUsageEv)
NOTHING(_ZNK7android6Sensor13getResolutionEv)
NOTHING(_ZNK7android6Sensor7getNameEv)
NOTHING(_ZNK7android6Sensor7getTypeEv)
NOTHING(_ZNK7android6Sensor9getHandleEv)
NOTHING(_ZNK7android6Sensor9getVendorEv)

}  // extern "C"
