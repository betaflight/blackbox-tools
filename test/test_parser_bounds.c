// Regression test for logs whose header or frames point outside the parser's arrays.
//
// Usage: built by the test Makefile, run by 'make -C test check'.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#ifndef O_BINARY
#define O_BINARY 0
#endif

#include "../src/parser.h"

typedef struct {
    char data[16384];
    size_t len;
} Fixture;

typedef void (*CheckLog)(flightLog_t *log);

static int g_frames;
static int64_t g_lastFrame[FLIGHT_LOG_MAX_FIELDS];

static void onFrame(flightLog_t *log, bool frameValid, int64_t *frame, uint8_t frameType, int fieldCount, int frameOffset, int frameSize)
{
    (void) log; (void) frameType; (void) frameOffset; (void) frameSize;
    assert(frameValid);
    assert(fieldCount <= FLIGHT_LOG_MAX_FIELDS);
    memcpy(g_lastFrame, frame, fieldCount * sizeof(*frame));
    g_frames++;
}

static void append(Fixture *fixture, const void *data, size_t len)
{
    assert(fixture->len + len <= sizeof(fixture->data));
    memcpy(fixture->data + fixture->len, data, len);
    fixture->len += len;
}

static void appendText(Fixture *fixture, const char *text)
{
    append(fixture, text, strlen(text));
}

static void appendRepeated(Fixture *fixture, const char *text, int count)
{
    for (int i = 0; i < count; i++) {
        appendText(fixture, text);
    }
}

static void begin(Fixture *fixture)
{
    fixture->len = 0;
    appendText(fixture, "H Product:Blackbox flight data recorder by Nicholas Sherlock\nH Data version:2\n");
}

static void parse(const Fixture *fixture, int expectedFrames, CheckLog check)
{
    char path[] = "test_parser_bounds_XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0);
    assert(write(fd, fixture->data, fixture->len) == (ssize_t) fixture->len);
    close(fd);

    fd = open(path, O_RDONLY | O_BINARY);
    assert(fd >= 0);

    flightLog_t *log = flightLogCreate(fd);
    assert(log);
    g_frames = 0;
    flightLogParse(log, 0, NULL, onFrame, NULL, false);
    if (check) {
        check(log);
    }
    flightLogDestroy(log);
    close(fd);
    unlink(path);

    assert(g_frames == expectedFrames);
}

static void checkFieldCount(flightLog_t *log)
{
    assert(log->frameDefs['I'].fieldCount == FLIGHT_LOG_MAX_FIELDS);
    assert(log->frameDefs['P'].fieldCount == FLIGHT_LOG_MAX_FIELDS);
}

static void testTooManyFields(void)
{
    Fixture fixture;
    begin(&fixture);
    appendText(&fixture, "H Field I name:loopIteration,time");
    appendRepeated(&fixture, ",x", 300);
    appendText(&fixture, "\n");
    parse(&fixture, 0, checkFieldCount);
}

static void checkNoIndexes(flightLog_t *log)
{
    const int *indexes = (const int *) &log->mainFieldIndexes;

    for (size_t i = 0; i < sizeof(log->mainFieldIndexes) / sizeof(int); i++) {
        assert(indexes[i] == -1);
    }

    indexes = (const int *) &log->gpsFieldIndexes;

    for (size_t i = 0; i < sizeof(log->gpsFieldIndexes) / sizeof(int); i++) {
        assert(indexes[i] == -1);
    }
}

static void testFieldIndexes(void)
{
    static const char * const names[] = {
        "axisP[%d]", "axisI[%d]", "axisD[%d]", "gyroData[%d]", "gyroADC[%d]", "magADC[%d]", "accSmooth[%d]",
        "servo[%d]", "motor[%d]", "rcCommand[%d]"
    };
    static const int badIndexes[] = {-100000, -1, 8, 100, 100000};
    Fixture fixture;
    char name[64];

    for (size_t i = 0; i < sizeof(badIndexes) / sizeof(badIndexes[0]); i++) {
        for (size_t j = 0; j < sizeof(names) / sizeof(names[0]); j++) {
            begin(&fixture);
            snprintf(name, sizeof(name), names[j], badIndexes[i]);
            appendText(&fixture, "H Field I name:");
            appendText(&fixture, name);
            appendText(&fixture, "\n");
            parse(&fixture, 0, checkNoIndexes);
        }

        begin(&fixture);
        snprintf(name, sizeof(name), "H Field G name:GPS_coord[%d]\n", badIndexes[i]);
        appendText(&fixture, name);
        parse(&fixture, 0, checkNoIndexes);
    }

    // One past the end of a three-axis array lands on its neighbour
    begin(&fixture);
    appendText(&fixture, "H Field I name:axisP[3],axisI[3],axisD[3],gyroADC[3],magADC[3],accSmooth[3],axisP\n");
    parse(&fixture, 0, checkNoIndexes);
}

static void checkUnknownVersion(flightLog_t *log)
{
    assert(log->private->fcVersion[0] == '\0');
}

static void checkVersionTerminated(flightLog_t *log)
{
    assert(strlen(log->private->fcVersion) == sizeof(log->private->fcVersion) - 1);
}

static void checkVersion(flightLog_t *log)
{
    assert(strcmp(log->private->fcVersion, "4.5.1") == 0);
}

static void testFirmwareRevision(void)
{
    Fixture fixture;

    begin(&fixture);
    appendText(&fixture, "H Firmware revision:Betaflight 4.5.1 (77d01ba3b) STM32F405\n");
    parse(&fixture, 0, checkVersion);

    begin(&fixture);
    appendText(&fixture, "H Firmware revision:\n");
    parse(&fixture, 0, checkUnknownVersion);

    begin(&fixture);
    appendText(&fixture, "H Firmware revision:Betaflight\n");
    parse(&fixture, 0, checkUnknownVersion);

    begin(&fixture);
    appendText(&fixture, "H Firmware revision:Betaflight ");
    appendRepeated(&fixture, "9", 900);
    appendText(&fixture, "\n");
    parse(&fixture, 0, checkVersionTerminated);
}

// The last field starts a group encoding that carries more values than there are fields left.
static void testGroupPastLastField(const char *encoding, const char *group, size_t groupLen)
{
    static const char iteration[] = {0, 1, 2};
    Fixture fixture;

    begin(&fixture);
    appendText(&fixture, "H Field I name:loopIteration,time");
    appendRepeated(&fixture, ",x", FLIGHT_LOG_MAX_FIELDS - 2);
    appendText(&fixture, "\nH Field I signed:0");
    appendRepeated(&fixture, ",0", FLIGHT_LOG_MAX_FIELDS - 1);
    appendText(&fixture, "\nH Field I predictor:0");
    appendRepeated(&fixture, ",0", FLIGHT_LOG_MAX_FIELDS - 1);
    appendText(&fixture, "\nH Field I encoding:1,1");
    appendRepeated(&fixture, ",9", FLIGHT_LOG_MAX_FIELDS - 3);
    appendText(&fixture, encoding);
    appendText(&fixture, "\n");

    // One frame for each slot of the history ring
    for (int i = 0; i < 3; i++) {
        appendText(&fixture, "I");
        append(&fixture, &iteration[i], 1);
        append(&fixture, &iteration[i], 1);
        append(&fixture, group, groupLen);
    }

    parse(&fixture, 3, NULL);
    assert(g_lastFrame[FLIGHT_LOG_FIELD_INDEX_ITERATION] == 2);
    assert(g_lastFrame[FLIGHT_LOG_MAX_FIELDS - 1] == 1);
}

static void testPredictorWithoutHistory(const char *predictor)
{
    static const char frame[] = {'I', 0, 1, 5};
    Fixture fixture;

    begin(&fixture);
    appendText(&fixture, "H Field I name:loopIteration,time,x\nH Field I signed:0,0,0\nH Field I encoding:1,1,1\nH Field I predictor:0,0,");
    appendText(&fixture, predictor);
    appendText(&fixture, "\n");
    append(&fixture, frame, sizeof(frame));
    parse(&fixture, 1, NULL);
    assert(g_lastFrame[2] == 5);
}

static void checkIntervals(flightLog_t *log)
{
    assert(log->frameIntervalI == 1);
    assert(log->frameIntervalPNum == 1);
    assert(log->frameIntervalPDenom == 1);
}

static void checkCurrentMeter(flightLog_t *log)
{
    assert(flightLogAmperageADCToMilliamps(log, 100) == 0);
}

static void testZeroDivisors(void)
{
    static const char frames[] = {'I', 0, 1, 'I', 1, 2};
    Fixture fixture;

    begin(&fixture);
    appendText(&fixture, "H I interval:-5\nH P interval:1/0\nH Field I name:loopIteration,time\nH Field I signed:0,0\n"
        "H Field I predictor:0,0\nH Field I encoding:1,1\n");
    append(&fixture, frames, sizeof(frames));
    parse(&fixture, 2, checkIntervals);

    begin(&fixture);
    appendText(&fixture, "H currentMeter:0,0\n");
    parse(&fixture, 0, checkCurrentMeter);
}

int main(void)
{
    static const char tag8_4S16[] = {0x55, 0x11, 0x11};
    static const char tag2_3S32[] = {0x15};

    testTooManyFields();
    testFieldIndexes();
    testFirmwareRevision();
    testGroupPastLastField(",8", tag8_4S16, sizeof(tag8_4S16));
    testGroupPastLastField(",7", tag2_3S32, sizeof(tag2_3S32));
    testPredictorWithoutHistory("2");
    testPredictorWithoutHistory("3");
    testZeroDivisors();

    printf("PASS test_parser_bounds\n");
    return 0;
}
