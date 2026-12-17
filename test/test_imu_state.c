// Tests for the state of the simulated IMU (src/imu.c), used by blackbox_decode --simulate-imu.
//
// 1. imuInit() must reset the gravity estimate. Otherwise a log decoded after another log
//    starts with the attitude the previous log ended with.
// 2. A high-G reading must not pass the 0.85 G .. 1.15 G gate of the accelerometer correction.
//    The squared magnitude times 100 overflowed 32 bits above about 2.2 G (acc_1G 2048), and the
//    wrapped value could fall inside the gate.
//
// Usage: built by the test Makefile, run by 'make -C test check'.
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "../src/imu.h"

#define ACC_1G 2048
// Any value: the tests use zero gyro rates.
#define GYRO_SCALE 1e-8f
#define SAMPLE_INTERVAL_US 1000

static uint32_t now;

static attitude_t step(int16_t ax, int16_t ay, int16_t az)
{
    int16_t gyro[3] = {0, 0, 0};
    int16_t acc[3] = {ax, ay, az};
    attitude_t attitude;

    now += SAMPLE_INTERVAL_US;
    updateEstimatedAttitude(gyro, acc, NULL, now, ACC_1G, GYRO_SCALE, &attitude);

    return attitude;
}

static double degrees(float radians)
{
    return radians * 180.0 / M_PI;
}

int main(void)
{
    attitude_t attitude;

    // 1. Converge on a 90 degree roll (gravity along +Y), then start a new log that is level.
    imuInit();
    now = 0;
    for (int i = 0; i < 5000; i++) {
        attitude = step(0, ACC_1G, 0);
    }
    assert(fabs(degrees(attitude.roll) - 90) < 1);

    imuInit();
    now = 0;
    attitude = step(0, 0, ACC_1G);
    if (fabs(degrees(attitude.roll)) > 1) {
        fprintf(stderr, "FAIL first sample of a level log after imuInit(): roll %.1f deg, expected 0\n", degrees(attitude.roll));
        assert(0);
    }

    // 2. Level, then a 3.32 G reading along X. 6805^2 * 100 / 2048^2 is 1104 (11 G^2), far outside the gate.
    //    With 32-bit arithmetic it wrapped to 80, inside the gate, and the correction tilted the estimate.
    imuInit();
    now = 0;
    for (int i = 0; i < 5000; i++) {
        attitude = step(0, 0, ACC_1G);
    }
    assert(fabs(degrees(attitude.pitch)) < 1);

    for (int i = 0; i < 100; i++) {
        attitude = step(6805, 0, 0);
    }
    if (fabs(degrees(attitude.pitch)) > 0.01) {
        fprintf(stderr, "FAIL high-G reading changed the attitude: pitch %.2f deg, expected 0\n", degrees(attitude.pitch));
        assert(0);
    }

    printf("PASS test_imu_state\n");
    return 0;
}
