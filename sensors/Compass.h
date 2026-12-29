/*
 * Copyright (C) 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Magnetometer calibration and orientation, independent of Android so that it
 * can be tested on the host.
 */
#ifndef HAWAII_COMPASS_H
#define HAWAII_COMPASS_H

#include <math.h>
#include <stdio.h>

struct Vec3 {
    float x, y, z;
    Vec3 operator-(const Vec3 &o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator*(float f) const { return { x * f, y * f, z * f }; }
    float dot(const Vec3 &o) const { return x * o.x + y * o.y + z * o.z; }
    float length() const { return sqrtf(dot(*this)); }
    Vec3 cross(const Vec3 &o) const {
        return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x };
    }
};

/*
 * Finds the constant field of the phone itself (hard iron offset). While the
 * phone is turned, readings lie on a sphere around that offset; fit one through
 * a set of well separated readings.
 */
class MagCalibration {
public:
    enum Accuracy { UNRELIABLE = 0, LOW = 1, MEDIUM = 2, HIGH = 3 };

    MagCalibration() : mOffset{ 0, 0, 0 }, mRadius(0), mAccuracy(UNRELIABLE), mCount(0), mNext(0),
            mOutliers(0) {}

    Vec3 apply(const Vec3 &raw) const { return raw - mOffset; }
    Accuracy accuracy() const { return mAccuracy; }
    const Vec3 &offset() const { return mOffset; }

    /* Returns true if the calibration changed. */
    bool add(const Vec3 &raw) {
        if (mAccuracy != UNRELIABLE) {
            /* magnetised, or next to something magnetic: start over if it lasts */
            const float r = apply(raw).length();
            if (r > mRadius * 1.4f || r < mRadius * 0.6f) {
                if (++mOutliers >= kMaxOutliers) {
                    mAccuracy = UNRELIABLE;
                    mCount = mNext = mOutliers = 0;
                    return true;
                }
                return false;
            }
            mOutliers = 0;
        }
        for (int i = 0; i < mCount; i++)
            if ((raw - mSamples[i]).length() < kMinDistance)
                return false;
        mSamples[mNext] = raw;
        mNext = (mNext + 1) % kSamples;
        if (mCount < kSamples)
            mCount++;
        return mCount >= kMinSamples && fit();
    }

    bool load(const char *path) {
        FILE *f = fopen(path, "re");
        if (!f)
            return false;
        Vec3 o;
        float r;
        const bool ok = fscanf(f, "%f %f %f %f", &o.x, &o.y, &o.z, &r) == 4
                && o.length() < 3000 && r >= kMinField && r <= kMaxField;
        fclose(f);
        if (ok) {
            mOffset = o;
            mRadius = r;
            mAccuracy = MEDIUM;
        }
        return ok;
    }

    bool save(const char *path) const {
        FILE *f = fopen(path, "we");
        if (!f)
            return false;
        const bool ok = fprintf(f, "%.3f %.3f %.3f %.3f\n", mOffset.x, mOffset.y, mOffset.z,
                mRadius) > 0;
        return (fclose(f) == 0) && ok;
    }

private:
    static const int kSamples = 64, kMinSamples = 10, kMaxOutliers = 100;
    /* microtesla; the earth's field is 25 to 65 */
    static constexpr float kMinDistance = 12, kMinField = 15, kMaxField = 90;

    bool fit() {
        /* |p|^2 = 2 p.c + (r^2 - |c|^2), least squares around the mean */
        Vec3 mean = { 0, 0, 0 };
        for (int i = 0; i < mCount; i++)
            mean = mean - mSamples[i] * (-1.0f / mCount);
        double a[4][5] = {};
        for (int i = 0; i < mCount; i++) {
            const Vec3 p = mSamples[i] - mean;
            const double row[5] = { p.x, p.y, p.z, 1, p.dot(p) };
            for (int j = 0; j < 4; j++)
                for (int k = 0; k < 5; k++)
                    a[j][k] += row[j] * row[k];
        }
        for (int c = 0; c < 4; c++) {
            int pivot = c;
            for (int r = c + 1; r < 4; r++)
                if (fabs(a[r][c]) > fabs(a[pivot][c]))
                    pivot = r;
            /* readings (almost) in one plane don't define a sphere */
            if (fabs(a[pivot][c]) < 1.0)
                return false;
            for (int k = 0; k < 5; k++) {
                const double t = a[c][k]; a[c][k] = a[pivot][k]; a[pivot][k] = t;
            }
            for (int r = 0; r < 4; r++) {
                if (r == c)
                    continue;
                const double f = a[r][c] / a[c][c];
                for (int k = c; k < 5; k++)
                    a[r][k] -= f * a[c][k];
            }
        }
        const Vec3 center = { float(a[0][4] / a[0][0] / 2), float(a[1][4] / a[1][1] / 2),
                float(a[2][4] / a[2][2] / 2) };
        const float r2 = float(a[3][4] / a[3][3]) + center.dot(center);
        if (!(r2 > kMinField * kMinField && r2 < kMaxField * kMaxField))
            return false;
        const float radius = sqrtf(r2);

        float error = 0;
        Vec3 lo = { 0, 0, 0 }, hi = { 0, 0, 0 };
        for (int i = 0; i < mCount; i++) {
            const Vec3 p = mSamples[i] - mean - center;
            const float e = p.length() - radius;
            error += e * e;
            lo = { fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z) };
            hi = { fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z) };
        }
        error = sqrtf(error / mCount) / radius;
        const Vec3 s = hi - lo;
        const float coverage = fminf(s.x, fminf(s.y, s.z)) / radius;    /* 2 is all around */
        if (error > 0.12f || coverage < 0.7f)
            return false;

        const Accuracy accuracy = error < 0.05f && coverage > 1.1f ? HIGH : MEDIUM;
        if (accuracy < mAccuracy)
            return false;       /* turned less than last time, keep that result */
        mOffset = center - mean * -1.0f;
        mRadius = radius;
        mAccuracy = accuracy;
        return true;
    }

    Vec3 mOffset;
    float mRadius;
    Accuracy mAccuracy;
    Vec3 mSamples[kSamples];
    int mCount, mNext, mOutliers;
};

/* Android's (legacy) orientation: azimuth, pitch and roll in degrees. */
static inline bool computeOrientation(const Vec3 &acc, const Vec3 &mag, Vec3 *out) {
    const Vec3 e = mag.cross(acc);
    const float g = acc.length(), h = e.length();
    /* free fall, or field parallel to gravity */
    if (g < 1.0f || h < 0.05f * g * mag.length() || h == 0)
        return false;
    const Vec3 up = acc * (1 / g), east = e * (1 / h), north = up.cross(east);
    const float deg = 180.0f / float(M_PI);
    out->x = atan2f(-north.x, east.x) * deg;
    if (out->x < 0)
        out->x += 360;
    out->y = atan2f(-up.y, up.z) * deg;
    out->z = asinf(fmaxf(-1, fminf(1, up.x))) * deg;
    return true;
}

#endif
