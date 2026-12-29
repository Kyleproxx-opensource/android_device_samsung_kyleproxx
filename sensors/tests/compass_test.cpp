/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Host test: g++ -std=c++11 -Wall compass_test.cpp -o /tmp/t && /tmp/t
 */
#include "../Compass.h"
#include <stdlib.h>

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAILED %s:%d %s ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); puts(""); } } while (0)
static float rnd(float a) { return a * (2.0f * rand() / RAND_MAX - 1); }

/* device axes for a phone turned by azimuth, then pitch, then roll (legacy signs) */
static Vec3 toDevice(Vec3 w, float az, float pitch, float roll) {
    const float d = M_PI / 180;
    float c = cosf(az * d), s = sinf(az * d);
    w = { w.x * c - w.y * s, w.x * s + w.y * c, w.z };
    c = cosf(-pitch * d); s = sinf(-pitch * d);
    w = { w.x, w.y * c + w.z * s, -w.y * s + w.z * c };
    c = cosf(roll * d); s = sinf(roll * d);
    return { w.x * c + w.z * s, w.y, -w.x * s + w.z * c };
}

int main() {
    const Vec3 g = { 0, 0, 9.81f }, field = { 0, 22, -40 };
    for (int az = 0; az < 360; az += 15)
        for (int p = -60; p <= 60; p += 20) {
            Vec3 o;
            CHECK(computeOrientation(toDevice(g, az, p, 0), toDevice(field, az, p, 0), &o), "az %d", az);
            const float da = remainderf(o.x - az, 360);
            CHECK(fabsf(da) < 0.1f && fabsf(o.y - p) < 0.1f && fabsf(o.z) < 0.1f, "az %d p %d: %f %f %f", az, p, o.x, o.y, o.z);
        }
    Vec3 o;
    computeOrientation(toDevice(g, 0, 0, 30), toDevice(field, 0, 0, 30), &o);
    CHECK(fabsf(o.z - 30) < 0.1f && fabsf(o.y) < 0.1f, "%f %f", o.y, o.z);
    CHECK(!computeOrientation({ 0, 0, 0 }, field, &o), "free fall");
    CHECK(!computeOrientation(g, { 0, 0, 40 }, &o), "parallel");

    for (int run = 0; run < 200; run++) {
        srand(run);
        const Vec3 offset = { rnd(400), rnd(400), rnd(400) };
        MagCalibration c;
        /* lying still, then spinning flat: must not claim to be calibrated */
        for (int i = 0; i < 2000; i++) {
            Vec3 m = toDevice(field, i < 500 ? 10 : i, 0, 0) - offset * -1;
            c.add({ m.x + rnd(0.6f), m.y + rnd(0.6f), m.z + rnd(0.6f) });
        }
        CHECK(c.accuracy() == MagCalibration::UNRELIABLE, "run %d flat gives %d", run, c.accuracy());
        /* figure of eight */
        for (int i = 0; i < 600; i++) {
            Vec3 m = toDevice(field, i * 2, 80 * sinf(i * 0.05f), 70 * sinf(i * 0.083f)) - offset * -1;
            c.add({ m.x + rnd(0.6f), m.y + rnd(0.6f), m.z + rnd(0.6f) });
        }
        const float e = (c.offset() - offset).length();
        CHECK(c.accuracy() == MagCalibration::HIGH && e < 2, "run %d accuracy %d error %f", run, c.accuracy(), e);
        /* magnetised case: notices and recovers */
        const Vec3 moved = offset - Vec3{ -120, 60, 0 };
        for (int i = 0; i < 1200; i++) {
            Vec3 m = toDevice(field, i * 2, 80 * sinf(i * 0.05f), 70 * sinf(i * 0.083f)) - moved * -1;
            c.add({ m.x + rnd(0.6f), m.y + rnd(0.6f), m.z + rnd(0.6f) });
        }
        CHECK((c.offset() - moved).length() < 3, "run %d did not recover: %f", run, (c.offset() - moved).length());
        if (!run) {
            MagCalibration d;
            CHECK(c.save("/tmp/compass_test.cal") && d.load("/tmp/compass_test.cal")
                    && (d.offset() - c.offset()).length() < 0.01f, "save");
            remove("/tmp/compass_test.cal");
        }
    }
    puts(failed ? "FAILED" : "OK");
    return failed != 0;
}
