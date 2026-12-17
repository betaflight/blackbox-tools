// Regression test for the gyro_scale header conversion in the parser.
//
// Baseflight logs a gyro_scale that gives radians per microsecond. Cleanflight and
// Betaflight log degrees per second, which the parser converts to radians per
// microsecond so one IMU serves all firmwares. Betaflight logs say
// "Firmware type:Betaflight", which the parser used to treat as Baseflight, so their
// scale was left unconverted: gyro rates came out ~57 million times too large and
// the simulated IMU attitude was garbage.
//
// Usage: built by the test Makefile, run by 'make -C test check'.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#ifndef O_BINARY
#define O_BINARY 0
#endif

#include "../src/parser.h"

static void onFrame(flightLog_t *log, bool frameValid, int64_t *frame, uint8_t frameType, int fieldCount, int frameOffset, int frameSize)
{
    (void) log; (void) frameValid; (void) frame; (void) frameType; (void) fieldCount; (void) frameOffset; (void) frameSize;
}

// Parse a log made of the given firmware header lines, gyro_scale 1.0 (0x3f800000)
// and one I frame, and return the gyro scale the parser ended up with.
static float parsedGyroScale(const char *firmwareHeaders, FirmwareType *firmwareType)
{
    char log[1024];
    int len = snprintf(log, sizeof(log),
        "H Product:Blackbox flight data recorder by Nicholas Sherlock\n"
        "H Data version:2\n"
        "H Field I name:loopIteration,time\n"
        "H Field I signed:0,0\n"
        "H Field I predictor:0,0\n"
        "H Field I encoding:1,1\n"
        "%s"
        "H gyro_scale:0x3f800000\n", firmwareHeaders);
    assert(len > 0 && len + 3 <= (int) sizeof(log));

    // One I frame: iteration 0, time 1 (unsigned VB). Appended by hand because it contains a NUL byte.
    log[len++] = 'I';
    log[len++] = 0;
    log[len++] = 1;

    // Created in the current directory: a native Windows build cannot resolve a POSIX /tmp path.
    char tmpl[] = "test_gyroscale_log_XXXXXX";
    int wfd = mkstemp(tmpl);
    assert(wfd >= 0);
    assert(write(wfd, log, len) == len);
    close(wfd);

    int fd = open(tmpl, O_RDONLY | O_BINARY);
    assert(fd >= 0);

    flightLog_t *flightLog = flightLogCreate(fd);
    assert(flightLog);
    assert(flightLogParse(flightLog, 0, NULL, onFrame, NULL, false));

    float scale = flightLog->sysConfig.gyroScale;
    *firmwareType = flightLog->sysConfig.firmwareType;

    flightLogDestroy(flightLog);
    close(fd);
    unlink(tmpl);

    return scale;
}

static bool closeTo(float actual, double expected)
{
    return fabs(actual - expected) <= fabs(expected) * 1e-5;
}

int main(void)
{
    const double degPerSecToRadPerUs = M_PI / 180.0 * 0.000001;
    FirmwareType type;

    // Modern Betaflight: degrees per second, must be converted.
    float scale = parsedGyroScale(
        "H Firmware type:Betaflight\n"
        "H Firmware revision:Betaflight 2025.12.0 (norevision) STM32H743\n", &type);
    assert(type == FIRMWARE_TYPE_BETAFLIGHT);
    assert(closeTo(scale, degPerSecToRadPerUs));

    // Old Betaflight wrote "Firmware type:Cleanflight": already converted before the fix.
    scale = parsedGyroScale(
        "H Firmware type:Cleanflight\n"
        "H Firmware revision:Betaflight 3.0.0 (norevision) NAZE\n", &type);
    assert(closeTo(scale, degPerSecToRadPerUs));

    // Cleanflight: degrees per second, converted.
    scale = parsedGyroScale("H Firmware type:Cleanflight\n", &type);
    assert(type == FIRMWARE_TYPE_CLEANFLIGHT);
    assert(closeTo(scale, degPerSecToRadPerUs));

    // Baseflight: already radians per microsecond, left as is.
    scale = parsedGyroScale("H Firmware type:Baseflight\n", &type);
    assert(type == FIRMWARE_TYPE_BASEFLIGHT);
    assert(closeTo(scale, 1.0));

    printf("PASS test_gyroscale\n");
    return 0;
}
