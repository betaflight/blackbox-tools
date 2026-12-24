// Test for calculateAccelerationInEarthFrame(), used by blackbox_decode --acceleration-csys earth.
//
// The accelerometer measures specific force. With the craft at rest the reading is gravity alone,
// so rotating it into the earth frame and removing 1G must give zero for any attitude. The body
// reading for a given attitude follows the convention updateEstimatedAttitude() uses to derive
// roll and pitch from the gravity vector:
//   roll = atan2(Y, Z), pitch = atan2(-X, sqrt(Y^2 + Z^2))
// so acc = 1G * (-sin(pitch), cos(pitch) sin(roll), cos(pitch) cos(roll)).
//
// Usage: built by the test Makefile, run by 'make -C test check'.
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "../src/imu.h"

#define ACC_1G 2048
#define DEG(x) ((x) * M_PI / 180.0)

// Allowed error, in raw units: the body reading is rounded to int16, so allow a couple of LSBs.
#define TOLERANCE 3.0f

static void checkAtRest(double rollDeg, double pitchDeg, double headingDeg)
{
    double roll = DEG(rollDeg), pitch = DEG(pitchDeg);
    int16_t acc[3] = {
        (int16_t) lround(-sin(pitch) * ACC_1G),
        (int16_t) lround(cos(pitch) * sin(roll) * ACC_1G),
        (int16_t) lround(cos(pitch) * cos(roll) * ACC_1G),
    };
    attitude_t attitude = { .roll = (float) roll, .pitch = (float) pitch, .heading = (float) DEG(headingDeg) };

    t_fp_vector earth = calculateAccelerationInEarthFrame(acc, &attitude, ACC_1G);

    if (fabsf(earth.V.X) > TOLERANCE || fabsf(earth.V.Y) > TOLERANCE || fabsf(earth.V.Z) > TOLERANCE) {
        fprintf(stderr, "FAIL roll %.0f pitch %.0f heading %.0f: earth acc (%.1f, %.1f, %.1f), expected (0, 0, 0)\n",
            rollDeg, pitchDeg, headingDeg, earth.V.X, earth.V.Y, earth.V.Z);
        assert(0);
    }
}

int main(void)
{
    static const double angles[] = {-150, -90, -45, -10, 0, 10, 45, 90, 150};
    static const double pitches[] = {-80, -45, -10, 0, 10, 45, 80};
    static const double headings[] = {0, 45, 90, 200, 315};

    for (unsigned r = 0; r < sizeof(angles) / sizeof(angles[0]); r++)
        for (unsigned p = 0; p < sizeof(pitches) / sizeof(pitches[0]); p++)
            for (unsigned h = 0; h < sizeof(headings) / sizeof(headings[0]); h++)
                checkAtRest(angles[r], pitches[p], headings[h]);

    // A level craft climbing at 0.5G: the earth frame keeps the vertical component, gravity removed.
    {
        int16_t acc[3] = {0, 0, ACC_1G + ACC_1G / 2};
        attitude_t attitude = { .roll = 0, .pitch = 0, .heading = (float) DEG(123) };
        t_fp_vector earth = calculateAccelerationInEarthFrame(acc, &attitude, ACC_1G);
        assert(fabsf(earth.V.X) < TOLERANCE && fabsf(earth.V.Y) < TOLERANCE);
        assert(fabsf(earth.V.Z - ACC_1G / 2) < TOLERANCE);
    }

    printf("PASS test_imu\n");
    return 0;
}
